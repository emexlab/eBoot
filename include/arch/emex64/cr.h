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

#ifndef __ARCH_EMEX64_CR_H
#define __ARCH_EMEX64_CR_H

#include <stdint.h>

#define EMEX64_CR_CREL      0
#define EMEX64_CR_CRKSP     1
#define EMEX64_CR_CREXC     2
#define EMEX64_CR_CRVEC     3
#define EMEX64_CR_CRPTB     4
#define EMEX64_CR_CRFPC     5
#define EMEX64_CR_CRISA     6
#define EMEX64_CR_CRSTAT    7
#define EMEX64_CR_CRTVEC    8
#define EMEX64_CR_CREPC     9
#define EMEX64_CR_CRCAUSE   10
#define EMEX64_CR_CRTVAL    11
#define EMEX64_CR_CRSCRATCH 12
#define EMEX64_CR_CRIAKEY   13
#define EMEX64_CR_CRDAKEY   14
#define EMEX64_CR_CRPAC     15

#define cr_read(cr)                                                             \
({                                                                              \
    uint64_t __v;                                                               \
    __asm__ __volatile__("cmovb %0, %1" : "=r"(__v) : "i"(cr));                 \
    __v;                                                                        \
})

#define cr_write(cr, val)                                                       \
do                                                                              \
{                                                                               \
    uint64_t __v = (uint64_t)(val);                                             \
    __asm__ __volatile__("cmov %0, %1" : : "i"(cr), "r"(__v) : "memory");       \
} while(0)

#endif /* __ARCH_EMEX64_CR_H */
