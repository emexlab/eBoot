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

#ifndef EBOOT_CONFIG_H
#define EBOOT_CONFIG_H

#ifndef __SecureROM__
#define __SecureROM__ 0
#endif /* __SecureROM__ */

#ifndef __LLB__
#define __LLB__ 0
#endif /* __LLB__ */

#ifndef __eBoot__
#define __eBoot__ 0
#endif /* __eBoot__ */

#ifndef __eBSS__
#define __eBSS__ 0
#endif /* __eBSS__ */

#ifndef __eBEC__
#define __eBEC__ 0
#endif /* __eBEC__ */

#if __SecureROM__ || __LLB__ || __eBoot__ || __eBSS__ || __eBEC__
#define __eBootSource__ 1
#else
#define __eBootSource__ 0
#endif /* __SecureROM__ || __LLB__ || __eBoot__ || __eBSS__ || __eBEC__ */

/* tlabel macro for libc */
#if __SecureROM__
#define __target_label__ "SecureROM"
#elif __LLB__
#define __target_label__ "LLB"
#elif __eBoot__
#define __target_label__ "eBoot"
#elif __eBSS__
#define __target_label__ "eBSS"
#elif __eBEC__
#define __target_label__ "eBEC"
#else
#define __target_label__ "Unknown"
#endif /* __SecureROM__ */

#endif /* EBOOT_CONFIG_H */
