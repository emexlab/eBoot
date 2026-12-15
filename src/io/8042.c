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

#define PS2_STATUS_OBF              0x01
#define PS2_STATUS_MOUSE_OBF        0x20

#define PS2_SCANCODE_EXTENDED       0xE0
#define PS2_SCANCODE_RELEASE        0x80

#define PS2_KEY_D                   0x20
#define PS2_KEY_R                   0x13
#define PS2_EXT_LEFT_CMD            0x5B
#define PS2_EXT_RIGHT_CMD           0x5C

static struct {
    bool extended;
    bool left_cmd;
    bool right_cmd;
} kbd_state = { 0 };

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
        if(is_mouse)
        {
            continue;
        }

        /* checking if extended */
        uint8_t scancode = (uint8_t)mmio_read64(EMEX64_8042_BASE + EMEX64_8042_DATA);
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
                verbosef("[%T:PS2IO] CMD + D detected\n");
            }
            else if(key == PS2_KEY_R)
            {
                verbosef("[%T:PS2IO] CMD + R detected\n");
            }
        }
    }
}

void keyboard_interrupt_init(void)
{
    interrupt_register_handler(EMEX64_IC_IRQ_8042, ps2_interrupt_handler);
}
