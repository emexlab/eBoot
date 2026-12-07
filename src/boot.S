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

/* some hardware definitions and rules */
#define EMEX64_PAGE_SIZE            0x2000
#define EMEX64_MMIO_BASE            0x0020000000000000

/* needed MMIO constants */
#define EMEX64_PLATFORM_BASE        (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 6))
#define EMEX64_PLATFORM_REG_PWR     EMEX64_PLATFORM_BASE

/* the early stack (lives in SRAM via .bss) */
    .section .bss
    .balign 16
early_stack:
    .space (EMEX64_PAGE_SIZE * 4)
early_stack_top:

/* this is the SecureROM's entry point =3 */
.section .text.entry, "ax"
.global _start
.type _start, @function
_start:
#ifdef __SecureROM__
    /* copy .data initializers from Mask ROM into SRAM */
    cpym __data_start, __data_load_start, __data_size

    /* zeroing the whole bss */
    setm __bss_start, 0, __bss_size

    /* early stack fixup (16-byte aligned in SRAM) */
    mov sp, early_stack_top - 16

    /*
     * branch and linking to the main symbol
     * of the SecureROM :3 (hopefully does not
     * return)
     */
    bl securerom_main@pcrel
#else
    add r2, pc, __stack_top@pcrel
    mov sp, r2
    bl eboot_main@plt
#endif /* __SecureROM__ */
.poweroff:
    /* telling platform device to turn off */
    stq EMEX64_PLATFORM_REG_PWR, 0
    b .poweroff@pcrel
