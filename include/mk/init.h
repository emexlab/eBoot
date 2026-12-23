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

#ifndef MK_INIT_H
#define MK_INIT_H

#include <stdint.h>
#include <mk/mk_return.h>

typedef mk_return_t (*initcall_t)(void);

/* lifetime markers */
#define __init      __attribute__((__section__(".init.text")))
#define __initdata  __attribute__((__section__(".init.data")))
#define __initconst __attribute__((__section__(".init.rodata")))
#define __used      __attribute__((__used__))

/* emit a function pointer into .initcall.<level>.init */
#define __define_initcall(fn, level)                                                                    \
    static const initcall_t __initcall_##fn##_##level                                                   \
    __used                                                                                              \
    __attribute__((__section__(".initcall." #level ".init"), __aligned__(sizeof(initcall_t)))) = (fn)

/* ordered initcall levels */
#define early_initcall(fn)  __define_initcall(fn, early)
#define core_initcall(fn)   __define_initcall(fn, 1)
#define arch_initcall(fn)   __define_initcall(fn, 3)
#define device_initcall(fn) __define_initcall(fn, 6)

mk_return_t do_early_initcalls(void);
mk_return_t do_initcalls(void);

#endif /* MK_INIT_H */
