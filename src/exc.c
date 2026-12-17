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

#include <stdio.h>
#include <arch/emex64/mmio.h>
#include <arch/emex64/cr.h>
#include <interrupt.h>
#include <exc.h>

#define EXC_UNKNOWN                 0b00000000
#define EXC_BAD_ACCESS              0b00000001
#define EXC_PERMISSION_DENIED       0b00000010
#define EXC_BAD_INSTRUCTION         0b00000011
#define EXC_BAD_ARITHMETIC          0b00000100
#define EXC_PAGE_FAULT              0b00000101
#define EXC_KTRR_VIOLATION          0b00000110
#define EXC_SVC                     0b00000111
#define EXC_POINTER_AUTHENTICATION  0b00001000
#define EXC_BREAKPOINT              0b00001001
#define EXC_MAX                     EXC_BREAKPOINT

static const char *exception_str = NULL;
static const char *exception_names[] = {
    [EXC_UNKNOWN] =                 "unknown",
    [EXC_BAD_ACCESS] =              "bad access",
    [EXC_PERMISSION_DENIED] =       "permission denied",
    [EXC_BAD_INSTRUCTION] =         "bad instruction",
    [EXC_BAD_ARITHMETIC] =          "bad arithmetic",
    [EXC_PAGE_FAULT] =              "page fault",
    [EXC_KTRR_VIOLATION] =          "ktrr violation",
    [EXC_SVC] =                     "svc",
    [EXC_POINTER_AUTHENTICATION] =  "pointer authentication",
    [EXC_BREAKPOINT] =              "breakpoint",
};

static const char *exception_str_for_code(uint64_t code)
{
    if(exception_str != NULL)
    {
        return exception_str;
    }
    if(code > EXC_MAX)
    {
        return exception_names[EXC_UNKNOWN];
    }
    return exception_names[code];
}

static void exception_putreg(const char *name,
                             uint64_t value)
{
    printf("%s: 0x%lx (%lu)\n", name, value, value);
}

static void exception_hang(void)
{
    printf("[%T] ur computer has likely hung it self, you shall resurrect it\n");
    for(;;)
    {
        __asm__ __volatile__("hlt" ::: "memory");
    }
}

void exception_handler(struct fw_frame *frame)
{
    uint64_t code = cr_read(EMEX64_CR_CREXC);

    printf("\n-- panic --\nexception code: 0x%lx\n", code);
    printf("reason: %s\n\n", exception_str_for_code(code));

    /* register dump by reading the interrupt stack frame */
    printf("-- register dump --\n");
    exception_putreg("pc", frame->pc);
    exception_putreg("sp", frame->sp);
    exception_putreg("fp", frame->fp);
    exception_putreg("cf", frame->cf);
    exception_putreg("fpc", frame->fpc);
    exception_putreg("r0", frame->r0);
    exception_putreg("r1", frame->r1);
    exception_putreg("r2", frame->r2);
    exception_putreg("r3", frame->r3);
    exception_putreg("r4", frame->r4);
    exception_putreg("r5", frame->r5);
    exception_putreg("r6", frame->r6);
    exception_putreg("r7", frame->r7);
    exception_putreg("r8", frame->r8);
    exception_putreg("r9", frame->r9);
    exception_putreg("rr", frame->rr);

    interrupt_unregister_all();

    frame->pc = (uint64_t)exception_hang;
    cr_write(EMEX64_CR_CREXC, 0);
}

[[noreturn]] void panic(const char *why)
{
    exception_str = why;
    __builtin_trap();
    __builtin_unreachable();
}

/*
 * the shit that makes sure new SecureROM/eBoot
 * can run on old hardware... remastered
 */
static volatile uintptr_t __probe_recover_pc = 0;
static void __exception_existance_exception_handler(struct fw_frame *frame)
{
    /* checking that it is bad access */
    uint64_t code = cr_read(EMEX64_CR_CREXC);
    if(code != EXC_BAD_ACCESS)
    {
        /* fuck it is not the probe */
        exception_handler(frame);
        return;
    }

    frame->pc = __probe_recover_pc;
    __probe_recover_pc = 0;
    cr_write(EMEX64_CR_CREXC, 0);
}

static bool __exception_phys_addr_is_readable(uintptr_t addr)
{
    /* the recovery fishhook =3 */
    __probe_recover_pc = (uintptr_t)&&fault;
    __asm__ volatile goto("" : : : "memory" : fault);
    (void)mmio_read64(addr);
    __probe_recover_pc = 0;
    return true;
fault:
    return false;
}

bool exception_phys_addr_is_readable(uintptr_t addr)
{
    /* swapping handlers */
    interrupt_handler_t old_handler = interrupt_get_handler(EMEX64_IC_IRQ_EXCEPTION);
    interrupt_unregister_handler(EMEX64_IC_IRQ_EXCEPTION);
    interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, __exception_existance_exception_handler);

    bool readable = __exception_phys_addr_is_readable(addr);

    /* swapping handlers back */
    interrupt_unregister_handler(EMEX64_IC_IRQ_EXCEPTION);
    if(old_handler != NULL)
    {
        /* if applicable */
        interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, old_handler);
    }

    return readable;
}
