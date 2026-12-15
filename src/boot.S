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

#ifdef __SecureROM__
/* the early stack (lives in SRAM via .bss) */
    .section .bss
    .balign 16
early_stack:
    .space (EMEX64_PAGE_SIZE * 4)
early_stack_top:
#endif /* __SecureROM__ */

#ifndef __SecureROM__
.section .text
.global relocate_self
.type relocate_self, @function
relocate_self:
    add r0, pc, _start@pcrel
    add r1, pc, __rela_dyn_start@pcrel
    add r2, pc, __rela_dyn_end@pcrel
.Lloop:
    add r4, r1, 24
    cmp r4, r2
    bgt .Lend@pcrel
    ldq r3, [r1 + 8]
    and r4, r3, 0xFFFFFFFF
    cmp r4, 10  /* R_EMEX64_RELATIVE */
    bne .Lskip@pcrel

    /* relocation destination = base + r_offset */
    ldq r6, [r1]
    add r7, r6, r0

    /* relocation value = base + r_addend */
    ldq r8, [r1 + 16]
    add r8, r0
    stq r7, r8
.Lskip:
    add r1, 24
    b .Lloop@pcrel
.Lend:
    wret
#endif /* __SecureROM__ */

/* this is the SecureROM's entry point =3 */
.section .text.entry, "ax"
.global _start
.type _start, @function
_start:
    /* zeroing the whole bss */
    add r2, pc, __bss_start@pcrel
    setm r2, 0, __bss_size

#ifdef __SecureROM__
    /* copy .data initializers from Mask ROM into SRAM */
    cpym __data_start, __data_load_start, __data_size

    /* early stack fixup (16-byte aligned in SRAM) */
    mov sp, early_stack_top - 16
#else
    add r2, pc, __stack_top@pcrel
    mov sp, r2
    blw relocate_self@pcrel
#endif /* __SecureROM__ */

    /*
     * branch and linking to the main symbol
     * of eBoot :3 (hopefully does not
     * return)
     */
    bl eboot_main@plt

.global fw_poweroff
.type fw_poweroff, @function
fw_poweroff:
.Lpoweroff_loop:
    /* telling platform device to turn off */
    stq EMEX64_PLATFORM_REG_PWR, 1  /* default shall be reboot */
    b .Lpoweroff_loop@pcrel
