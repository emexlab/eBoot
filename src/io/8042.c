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
#include <fw.h>
#include <io/8042.h>

#define EMEX64_8042_SIZE            0x10

#define EMEX64_8042_DATA            0x00
#define EMEX64_8042_STATUS          0x08

#define EMEX64_8042_MOUSE_BUFFER    (512 * 3 + 3)

/* shouldn't be here but who cares */
#define EMEX64_TIMER_SIZE           0x28
#define EMEX64_TIMER_REG_CTRL       0x00
#define EMEX64_TIMER_REG_COUNT      0x08
#define EMEX64_TIMER_REG_COMPARE    0x10
#define EMEX64_TIMER_REG_STATUS     0x18
#define EMEX64_TIMER_REG_FREQ       0x20

#define EMEX64_TIMER_CTRL_ENABLE    (1 << 0)
#define EMEX64_TIMER_CTRL_IRQ_EN    (1 << 1)
#define EMEX64_TIMER_CTRL_PERIODIC  (1 << 2)
#define EMEX64_TIMER_STATUS_IRQ     (1 << 0)

#define PS2_STATUS_OBF              0x01
#define PS2_STATUS_MOUSE_OBF        0x20

#define PS2_SCANCODE_EXTENDED       0xE0
#define PS2_SCANCODE_RELEASE        0x80

#define PS2_KEY_D                   0x20
#define PS2_KEY_R                   0x13
#define PS2_EXT_LEFT_CMD            0x5B
#define PS2_EXT_RIGHT_CMD           0x5C

static volatile struct {
    bool extended;
    bool left_cmd;
    bool right_cmd;
    EBootMode requested_mode;
} kbd_state = {0};

static void ps2_interrupt_handler(struct fw_frame *frame)
{
    (void)frame;
    while(1)
    {
        /* checking if it is done */
        uint64_t status = mmio_read64(EMEX64_8042_BASE + EMEX64_8042_STATUS);
        if((status & PS2_STATUS_OBF) == 0)
        {
            break;
        }

        /* checking if it is mouse (cuz we skip it) */
        bool is_mouse = (status & PS2_STATUS_MOUSE_OBF) != 0;
        uint8_t scancode = (uint8_t)mmio_read64(EMEX64_8042_BASE + EMEX64_8042_DATA);
        if(is_mouse)
        {
            continue;
        }

        /* checking if extended */
        if(scancode == PS2_SCANCODE_EXTENDED)
        {
            kbd_state.extended = true;
            continue;
        }

        bool released = (scancode & PS2_SCANCODE_RELEASE) != 0;
        uint8_t key = scancode & ~PS2_SCANCODE_RELEASE;

        /* handle CMD */
        if(kbd_state.extended)
        {
            kbd_state.extended = false;

            if(key == PS2_EXT_LEFT_CMD)
            {
                kbd_state.left_cmd = !released;
            }
            else if(key == PS2_EXT_RIGHT_CMD)
            {
                kbd_state.right_cmd = !released;
            }
            continue;
        }

        /* check if CMD is held */
        bool cmd_held = kbd_state.left_cmd || kbd_state.right_cmd;
        if(!released && cmd_held)
        {
            if(key == PS2_KEY_D)
            {
                kbd_state.requested_mode = kEBootModeDFU;
            }
            else if(key == PS2_KEY_R)
            {
                kbd_state.requested_mode = kEBootModeRecovery;
            }
        }
    }
}

static volatile bool timer_expired = false;

static void timer_interrupt_handler(struct fw_frame *frame)
{
    (void)frame;
    uint64_t status = mmio_read64(EMEX64_TIMER_BASE + EMEX64_TIMER_REG_STATUS);
    if((status & EMEX64_TIMER_STATUS_IRQ) != 0)
    {
        mmio_write64(EMEX64_TIMER_BASE + EMEX64_TIMER_REG_STATUS, EMEX64_TIMER_STATUS_IRQ);
        mmio_write64(EMEX64_TIMER_BASE + EMEX64_TIMER_REG_CTRL, EMEX64_TIMER_CTRL_ENABLE);
        timer_expired = true;
    }
}

EBootMode wait_on_combo(uint64_t sec)
{
    /* initialize timer */
    interrupt_register_handler(EMEX64_IC_IRQ_8042, ps2_interrupt_handler);
    mmio_write64(EMEX64_TIMER_BASE + EMEX64_TIMER_REG_CTRL, 0);
    mmio_write64(EMEX64_TIMER_BASE + EMEX64_TIMER_REG_STATUS, EMEX64_TIMER_STATUS_IRQ);
    interrupt_register_handler(EMEX64_IC_IRQ_TIMER, timer_interrupt_handler);
    mmio_write64(EMEX64_TIMER_BASE + EMEX64_TIMER_REG_CTRL, EMEX64_TIMER_CTRL_ENABLE);

    /* getting timer's native frequency */
    uint64_t freq = mmio_read64(EMEX64_TIMER_BASE + EMEX64_TIMER_REG_FREQ);
    if(freq == 0)
    {
        /* oop =< */
        interrupt_unregister_handler(EMEX64_IC_IRQ_TIMER);
        interrupt_unregister_handler(EMEX64_IC_IRQ_8042);
        return kbd_state.requested_mode;
    }

    uint64_t wait_ticks = freq * sec;
    uint64_t start = mmio_read64(EMEX64_TIMER_BASE + EMEX64_TIMER_REG_COUNT);

    timer_expired = false;

    mmio_write64(EMEX64_TIMER_BASE + EMEX64_TIMER_REG_STATUS, EMEX64_TIMER_STATUS_IRQ);
    mmio_write64(EMEX64_TIMER_BASE + EMEX64_TIMER_REG_COMPARE, start + wait_ticks);
    mmio_write64(EMEX64_TIMER_BASE + EMEX64_TIMER_REG_CTRL, EMEX64_TIMER_CTRL_ENABLE | EMEX64_TIMER_CTRL_IRQ_EN);

    while(!timer_expired)
    {
        if(kbd_state.requested_mode != kEBootModeNormal)
        {
            break;
        }
        uint64_t now = mmio_read64(EMEX64_TIMER_BASE + EMEX64_TIMER_REG_COUNT);
        if((now - start) >= wait_ticks)
        {
            break;
        }
        __asm__ volatile ("hlt");
    }

    mmio_write64(EMEX64_TIMER_BASE + EMEX64_TIMER_REG_CTRL, EMEX64_TIMER_CTRL_ENABLE);
    mmio_write64(EMEX64_TIMER_BASE + EMEX64_TIMER_REG_STATUS, EMEX64_TIMER_STATUS_IRQ);

    interrupt_unregister_handler(EMEX64_IC_IRQ_TIMER);
    interrupt_unregister_handler(EMEX64_IC_IRQ_8042);

    return kbd_state.requested_mode;
}
