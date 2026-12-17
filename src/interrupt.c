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

#include <interrupt.h>
#include <config.h>
#include <arch/emex64/mmio.h>
#include <arch/emex64/cr.h>

#define INTERRUPT_STACK_SIZE    EMEX64_PAGE_SIZE

static uint64_t ivec[EMEX64_IC_IRQ_MAX];
static interrupt_handler_t handlers[EMEX64_IC_IRQ_MAX];
static uint8_t interrupt_stack[INTERRUPT_STACK_SIZE] __attribute__((aligned(16)));

void interrupt_dispatch(struct fw_frame *frame);

__attribute__((naked)) static void interrupt_entry(void)
{
    __asm__ __volatile__(
        "push rr, er0, er1, er2, er3, er4, er5, er6, er7\n\t"
        "mov r0, fp\n\t"
        "bl interrupt_dispatch@plt\n\t"
        "pop er7, er6, er5, er4, er3, er2, er1, er0, rr\n\t"
        "iret");
}

void interrupt_dispatch(struct fw_frame *frame)
{
    uint64_t irq = mmio_read64(EMEX64_IC_REG_CURRENT);
    if(irq < EMEX64_IC_IRQ_MAX && handlers[irq] != NULL)
    {
        handlers[irq](frame);
    }
}

#if !__SecureROM__

static void interrupt_reset(void)
{
    mmio_write64(EMEX64_IC_REG_CTRL, 0);
    mmio_write64(EMEX64_IC_REG_ENABLED, 0);
    mmio_write64(EMEX64_IC_REG_PENDING, ~0UL);
    mmio_write64(EMEX64_IC_REG_ACK, mmio_read64(EMEX64_IC_REG_CURRENT));
    mmio_write64(EMEX64_IC_REG_VECTOR, 0);

    for(uint64_t irq = 0; irq < EMEX64_IC_IRQ_MAX; irq++)
    {
        ivec[irq] = 0;
        handlers[irq] = NULL;
    }
}

#endif /* !__SecureROM__ */

void interrupt_init(void)
{
    #if !__SecureROM__
    interrupt_reset();
    #endif /* !__SecureROM__ */

    /* the stack the CPU switches to for a handler */
    cr_write(EMEX64_CR_CRKSP, (uint64_t)interrupt_stack + INTERRUPT_STACK_SIZE - 8);

    /* setting up vector table onto interrupt controller */
    mmio_write64(EMEX64_IC_REG_VECTOR, (uint64_t)ivec);
    mmio_write64(EMEX64_IC_REG_ENABLED, 0);
    mmio_write64(EMEX64_IC_REG_CTRL, EMEX64_IC_CTRL_ENABLE);
}

void interrupt_register_handler(uint64_t irq,
                                interrupt_handler_t handler)
{
    if(irq >= EMEX64_IC_IRQ_MAX)
    {
        return;
    }

    handlers[irq] = handler;
    ivec[irq] = (uint64_t)interrupt_entry;
    mmio_write64(EMEX64_IC_REG_ENABLED, mmio_read64(EMEX64_IC_REG_ENABLED) | (1UL << irq));
}

void interrupt_unregister_handler(uint64_t irq)
{
    if(irq >= EMEX64_IC_IRQ_MAX)
    {
        return;
    }

    mmio_write64(EMEX64_IC_REG_ENABLED, mmio_read64(EMEX64_IC_REG_ENABLED) & ~(1UL << irq));
    ivec[irq] = 0;
    handlers[irq] = NULL;
}

interrupt_handler_t interrupt_get_handler(uint64_t irq)
{
    if(irq >= EMEX64_IC_IRQ_MAX || !ivec[irq])
    {
        return NULL;
    }

    return handlers[irq];
}

void interrupt_unregister_all(void)
{
    for(uint64_t irq = 0; irq < EMEX64_IC_IRQ_MAX; irq++)
    {
        interrupt_unregister_handler(irq);
    }
}
