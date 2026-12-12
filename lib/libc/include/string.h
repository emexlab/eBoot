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

#ifndef __STRING_H
#define __STRING_H

#include <stddef.h>
#include <sys/cdefs.h>

__libc_export int memcmp(const void *a, const void *b, size_t n);
__libc_export void *memcpy(void *dst, const void *src, size_t n);
__libc_export void *memmove(void *dst, const void *src, size_t n);
__libc_export void *memset(void *dst, int value, size_t n);

__libc_export size_t strnlen(const char *s, size_t n);
__libc_export int strncmp(const char *s1, const char *s2, size_t n);
__libc_export int strcmp(const char *s1, const char *s2);
__libc_export size_t strlen(const char *s);
__libc_export char *strchr(const char *s, int c);

/* memset that never gets optimized away */
static inline int memset_s(void *s,
                           size_t smax,
                           int c,
                           size_t n)
{
    if(!s || n > smax)
    {
        return -1;
    }
    memset(s, c, n);
    __asm__ __volatile__("" : : "r"(s) : "memory");
    return 0;
}

#endif /* __STRING_H */
