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

#ifndef __STDLIB_H
#define __STDLIB_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <sys/cdefs.h>

[[noreturn]] __libc_export void abort(void);

/* heap mrrrrppp =3c */
__libc_export void malloc_init(uintptr_t start, size_t size);
__libc_export bool malloc_is_initialized(void);
__libc_export void *malloc(size_t size);
__libc_export void *calloc(size_t nmemb, size_t size);
__libc_export void *realloc(void *ptr, size_t size);
__libc_export void free(void *ptr);
__libc_export void *memalign(size_t alignment, size_t size);
__libc_export size_t malloc_max_aligned(size_t alignment);

#endif /* __STDLIB_H */
