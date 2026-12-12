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
    HIDDEN(__image_start = .);
    .text : ALIGN(16) {
        KEEP(*(.text.entry))
        *(.text .text.*)
    }
    .rodata : ALIGN(16) {
        *(.rodata .rodata.*)
    }
    .note.gnu.build-id : ALIGN(4) {
        HIDDEN(__build_id_start = .);
        KEEP(*(.note.gnu.build-id))
        HIDDEN(__build_id_end = .);
    }
    .dynsym : ALIGN(8) {
        HIDDEN(__dynsym_start = .);
        *(.dynsym)
        HIDDEN(__dynsym_end = .);
    }
    .dynstr : {
        HIDDEN(__dynstr_start = .);
        *(.dynstr)
        HIDDEN(__dynstr_end = .);
    }
    .data : ALIGN(16) {
        *(.data .data.*)
        *(.data.rel.ro .data.rel.ro.*)
    }
    .got : ALIGN(8) {
        HIDDEN(__got_start = .);
        *(.got .got.plt)
        HIDDEN(__got_end = .);
    }
    .rela.dyn : ALIGN(8) {
        HIDDEN(__rela_dyn_start = .);
        *(.rela.dyn)
        *(.rela.*)
        HIDDEN(__rela_dyn_end = .);
    }
    HIDDEN(__image_end = .);
    .bss (NOLOAD) : ALIGN(64) {
        HIDDEN(__bss_start = .);
        *(.bss .bss.*)
        *(COMMON)
        HIDDEN(__bss_end = .);
    }
    HIDDEN(__bss_size = SIZEOF(.bss));
    .stack (NOLOAD) : ALIGN(16) {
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
    }
}
