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

#ifndef __SYS_ATOMIC_H
#define __SYS_ATOMIC_H

#include <arch/cpu.h>

/* optional overrides for arch/cpu.h */
#ifndef compiler_barrier
#define compiler_barrier()                      __asm__ __volatile__("" : : : "memory")
#endif /* compiler_barrier */

/* atomic's */
#ifndef cpu_atomic_load_acq_u32
#define cpu_atomic_load_acq_u32(p)              __atomic_load_n((p), __ATOMIC_ACQUIRE)
#endif /* cpu_atomic_load_acq_u32 */

#ifndef cpu_atomic_load_rlx_u32
#define cpu_atomic_load_rlx_u32(p)              __atomic_load_n((p), __ATOMIC_RELAXED)
#endif /* cpu_atomic_load_rlx_u32 */

#ifndef cpu_atomic_store_rel_u32
#define cpu_atomic_store_rel_u32(p, v)          __atomic_store_n((p), (v), __ATOMIC_RELEASE)
#endif /* cpu_atomic_store_rel_u32 */

#ifndef cpu_atomic_store_rlx_u32
#define cpu_atomic_store_rlx_u32(p, v)          __atomic_store_n((p), (v), __ATOMIC_RELAXED)
#endif /* cpu_atomic_store_rlx_u32 */

#ifndef cpu_atomic_fetch_add_rlx_u32
#define cpu_atomic_fetch_add_rlx_u32(p, v)     __atomic_fetch_add((p), (v), __ATOMIC_RELAXED)
#endif /* cpu_atomic_fetch_add_rlx_u32 */

#ifndef cpu_atomic_fetch_add_rel_u32
#define cpu_atomic_fetch_add_rel_u32(p, v)     __atomic_fetch_add((p), (v), __ATOMIC_RELEASE)
#endif /* cpu_atomic_fetch_add_rel_u32 */

#ifndef cpu_atomic_fetch_add_acq_u32
#define cpu_atomic_fetch_add_acq_u32(p, v)     __atomic_fetch_add((p), (v), __ATOMIC_ACQUIRE)
#endif /* cpu_atomic_fetch_add_acq_u32 */

#ifndef cpu_atomic_fetch_add_acq_rel_u32
#define cpu_atomic_fetch_add_acq_rel_u32(p, v)     __atomic_fetch_add((p), (v), __ATOMIC_ACQ_REL)
#endif /* cpu_atomic_fetch_add_acq_rel_u32 */

#ifndef cpu_atomic_fetch_sub_rlx_u32
#define cpu_atomic_fetch_sub_rlx_u32(p, v)     __atomic_fetch_sub((p), (v), __ATOMIC_RELAXED)
#endif /* cpu_atomic_fetch_sub_rlx_u32 */

#ifndef cpu_atomic_fetch_sub_rel_u32
#define cpu_atomic_fetch_sub_rel_u32(p, v)     __atomic_fetch_sub((p), (v), __ATOMIC_RELEASE)
#endif /* cpu_atomic_fetch_sub_rel_u32 */

#ifndef cpu_atomic_fetch_sub_acq_u32
#define cpu_atomic_fetch_sub_acq_u32(p, v)     __atomic_fetch_sub((p), (v), __ATOMIC_ACQUIRE)
#endif /* cpu_atomic_fetch_sub_acq_u32 */

#ifndef cpu_atomic_fetch_sub_acq_rel_u32
#define cpu_atomic_fetch_sub_acq_rel_u32(p, v) __atomic_fetch_sub((p), (v), __ATOMIC_ACQ_REL)
#endif /* cpu_atomic_fetch_sub_acq_rel_u32 */

#ifndef cpu_atomic_fence_acq
#define cpu_atomic_fence_acq()                  __atomic_thread_fence(__ATOMIC_ACQUIRE)
#endif /* cpu_atomic_fence_acq */

#ifndef cpu_atomic_cas_acq_u32
#define cpu_atomic_cas_acq_u32(p, exp, des)     __atomic_compare_exchange_n((p), (exp), (des), false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)
#endif /* cpu_atomic_cas_acq_u32 */

#endif /* __SYS_ATOMIC_H */