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

OUTPUT_FORMAT("elf64-emex64")
ENTRY(_start)

MEMORY
{
    ROM  (rx)  : ORIGIN = 0x00000000, LENGTH = 256K
    SRAM (rwx) : ORIGIN = 0x00040000, LENGTH = 3840K
}

SECTIONS
{
    __image_start = ORIGIN(ROM);

    .text ORIGIN(ROM) : {
        __text_start = .;

        KEEP(*(.text.entry))
        *(.text .text.*)

        __text_end = .;
    } > ROM

    .rodata : {
        *(.rodata .rodata.*)
    } > ROM

    .data : ALIGN(16) {
        __data_start = .;
        *(.data .data.*)
        . = ALIGN(16);
        __data_end = .;
    } > SRAM AT > ROM

    __data_load_start = LOADADDR(.data);
    __data_size = __data_end - __data_start;
    __rom_end = LOADADDR(.data) + SIZEOF(.data);

    ASSERT(__rom_end <= ORIGIN(ROM) + LENGTH(ROM), "SecureROM exceeds 256 KiB Mask ROM")

    .bss (NOLOAD) : ALIGN(16) {
        __bss_start = .;
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(16);
        __bss_end = .;
    } > SRAM

    __bss_size = __bss_end - __bss_start;
    __emex64_exec_img_end = .;
    HIDDEN(__eboot_end = .);

    ASSERT(__data_start >= ORIGIN(SRAM), ".data starts before SRAM")
    ASSERT(__bss_end <= ORIGIN(SRAM) + LENGTH(SRAM), "SecureROM SRAM sections exceed 4 MiB")

    /* ATTENTION YOU CANNOT USE HEAP YET, DO NOT USE THIS MEMORY UNTIL ALL APIS USE HEAP MEMORY */
    _heap_start = .;
    . = ORIGIN(SRAM) + LENGTH(SRAM) - 0x4000;
    _heap_end = .;
    ASSERT(_heap_end >= _heap_start + 0x1000, "SecureROM SRAM exhausted by .data/.bss")

    /DISCARD/ : { *(.comment) *(.note.GNU-stack) *(.llvm_addrsig) }
}