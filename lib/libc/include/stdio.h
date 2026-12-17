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

#ifndef __STDIO_H
#define __STDIO_H

#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdbool.h>
#include <sys/cdefs.h>

#define PUT_REGISTERATION_FAILED    0xFFFF

__libc_export void putc(int c);
__libc_export void puts(const char *s);
__libc_export void put_size(uint64_t bytes, bool verbose);

/* TODO: shall return int, am aware */
__libc_export int printf(const char *fmt, ...);
__libc_export int verbosef(const char *fmt, ...);
__libc_export int vprintf(const char *fmt, va_list ap);
__libc_export int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap);
__libc_export int snprintf(char *buf, size_t size, const char *fmt, ...);
__libc_export void put_tlabel_set(const char *tlabel);
__libc_export const char *put_tlabel_get(void);

/* special non libc standard features */
typedef void (*put_fn)(int c);

struct put_sink {
    put_fn fn;
    bool always;
};

__libc_export int put_register(struct put_sink sink);
__libc_export void put_unregister(int idx);
__libc_export void verbose_set(bool enabled);
__libc_export bool verbose_get(void);

#endif /* __STDIO_H */
