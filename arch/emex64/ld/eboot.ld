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

OUTPUT_ARCH(emex64)
ENTRY(_start)

SECTIONS
{
    . = 0;

    HIDDEN(__eboot_start = .);

    /* text region */
    HIDDEN(__text_start = .);
    .text : ALIGN(0x2000) {
        KEEP(*(.text.entry))
        *(.text .text.*)
    }
    .init.text : ALIGN(0x2000) {
        __init_begin = .;
        *(.init.text .init.text.*)
    }
    .init.rodata : ALIGN(0x2000) {
        . = ALIGN(8);
        __initcall_start = .;
        KEEP(*(.initcall.early.init))
        . = ALIGN(8);
        __initcall1_start = .;
        KEEP(*(.initcall.1.init))
        . = ALIGN(8);
        __initcall3_start = .;
        KEEP(*(.initcall.3.init))
        . = ALIGN(8);
        __initcall6_start = .;
        KEEP(*(.initcall.6.init))
        . = ALIGN(8);
        __initcall_end = .;
    }
    .init.data : ALIGN(0x2000) {
        *(.init.data .init.data.*)
        __init_end = .;
    }
    HIDDEN(__text_end = .);

    /* data region */
    HIDDEN(__data_start = .);
    .rodata : ALIGN(0x2000) {
        *(.rodata .rodata.*)
    }
    .note.gnu.build-id : ALIGN(0x2000) {
        HIDDEN(__build_id_start = .);
        KEEP(*(.note.gnu.build-id))
        HIDDEN(__build_id_end = .);
    }
    .data : ALIGN(0x2000) {
        *(.data .data.*)
        *(.data.rel.ro .data.rel.ro.*)
    }
    .rela.dyn : ALIGN(0x2000) {
        HIDDEN(__rela_dyn_start = .);
        *(.rela.dyn)
        *(.rela.*)
        HIDDEN(__rela_dyn_end = .);
    }
    HIDDEN(__data_end = .);

    /* bss region */
    HIDDEN(__bss_start = .);
    .bss (NOLOAD) : ALIGN(0x2000) {
        *(.bss .bss.*)
        *(COMMON)
    }
    HIDDEN(__bss_end = .);
    HIDDEN(__bss_size = SIZEOF(.bss));

    /* stack complex */
    .stack_guard (NOLOAD) : ALIGN(0x2000) {
        HIDDEN(__stack_guard_start = .);
        /*
         * so guard page is one page size long
         * by leaverging the page alignment.
         */
        . += 0x1;
        HIDDEN(__stack_guard_end = .);
    }
    .stack (NOLOAD) : ALIGN(0x2000) {
        HIDDEN(__stack_bottom = .);
        . += 0x10000;
        HIDDEN(__stack_top = . - 8);
        HIDDEN(__stack_end = .);
    }

    HIDDEN(__eboot_end = .);

    /DISCARD/ : {
        *(.interp)
        *(.dynamic)
        *(.hash)
        *(.gnu.hash)
        *(.note .note.*)
        *(.comment)
        *(.eh_frame .eh_frame_hdr)
        *(.dynsym .dynstr)
        *(.got)
    }
}
