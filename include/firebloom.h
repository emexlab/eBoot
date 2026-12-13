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

#ifndef EBOOT_FIREBLOOM_H
#define EBOOT_FIREBLOOM_H

#include <stddef.h>
#include <stdint.h>

/* spatial bounds qualifiers */
#if defined(__has_feature) && __has_feature(bounds_safety)
#define FB_SINGLE                               __single
#define FB_INDEXABLE                            __indexable
#define FB_BIDI_INDEXABLE                       __bidi_indexable
#define FB_UNSAFE_INDEXABLE                     __unsafe_indexable
#define FB_COUNTED_BY(n)                        __counted_by(n)
#define FB_SIZED_BY(bytes)                      __sized_by(bytes)
#define FB_ENDED_BY(end_ptr)                    __ended_by(end_ptr)
#else
#define FB_SINGLE
#define FB_INDEXABLE
#define FB_BIDI_INDEXABLE
#define FB_UNSAFE_INDEXABLE
#define FB_COUNTED_BY(n)
#define FB_SIZED_BY(bytes)
#define FB_ENDED_BY(end_ptr)
#endif /* defined(__has_feature) && __has_feature(bounds_safety) */

/* pointer forging */
#if defined(__has_feature) && __has_feature(bounds_safety)
#define FB_FORGE_SINGLE(T, addr)                __unsafe_forge_single(T *, (uintptr_t)(addr))
#define FB_FORGE_SIZED(T, addr, size_bytes)     __unsafe_forge_bidi_indexable(T *, (uintptr_t)(addr), (size_t)(size_bytes))
#define FB_FORGE_MMIO(T, addr, size_bytes)      __unsafe_forge_bidi_indexable(volatile T *, (uintptr_t)(addr), (size_t)(size_bytes))
#else
#define FB_FORGE_SINGLE(T, addr)                ((T *)(uintptr_t)(addr))
#define FB_FORGE_SIZED(T, addr, size_bytes)     ((void)(size_bytes), (T *)(uintptr_t)(addr))
#define FB_FORGE_MMIO(T, addr, size_bytes)      ((void)(size_bytes), (volatile T *)(uintptr_t)(addr))
#endif /* defined(__has_feature) && __has_feature(bounds_safety) */

/* reinterpret an existing pointer without dropping qualifiers */
#define FB_PTR_CAST(T, ptr)                     ((T *)(uintptr_t)(const volatile void *)(ptr))
#define FB_VOLATILE_CAST(T, ptr)                ((volatile T *)(uintptr_t)(const volatile void *)(ptr))
#define FB_ADDR(ptr)                            ((uintptr_t)(const volatile void *)(ptr))

/* strict aliasing safe MMIO / framebuffer typed accessors */
typedef uint16_t __attribute__((__may_alias__)) fb_alias16_t;
typedef uint32_t __attribute__((__may_alias__)) fb_alias32_t;
typedef uint64_t __attribute__((__may_alias__)) fb_alias64_t;

#define FB_MMIO_READ8(base, byte_off)           (*(const volatile uint8_t *)((const volatile uint8_t *)(base) + (size_t)(byte_off)))
#define FB_MMIO_READ16(base, byte_off)          (*(const volatile fb_alias16_t *)((const volatile uint8_t *)(base) + (size_t)(byte_off)))
#define FB_MMIO_READ32(base, byte_off)          (*(const volatile fb_alias32_t *)((const volatile uint8_t *)(base) + (size_t)(byte_off)))
#define FB_MMIO_READ64(base, byte_off)          (*(const volatile fb_alias64_t *)((const volatile uint8_t *)(base) + (size_t)(byte_off)))
#define FB_MMIO_WRITE8(base, byte_off, val)     (*(volatile uint8_t *)((volatile uint8_t *)(base) + (size_t)(byte_off)) = (uint8_t)(val))
#define FB_MMIO_WRITE16(base, byte_off, val)    (*(volatile fb_alias16_t *)((volatile uint8_t *)(base) + (size_t)(byte_off)) = (uint16_t)(val))
#define FB_MMIO_WRITE32(base, byte_off, val)    (*(volatile fb_alias32_t *)((volatile uint8_t *)(base) + (size_t)(byte_off)) = (uint32_t)(val))
#define FB_MMIO_WRITE64(base, byte_off, val)    (*(volatile fb_alias64_t *)((volatile uint8_t *)(base) + (size_t)(byte_off)) = (uint64_t)(val))

#endif /* EBOOT_FIREBLOOM_H */