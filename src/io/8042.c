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

        /* checking if it is mouse */
        bool is_mouse = (status & PS2_STATUS_MOUSE_OBF) != 0;
        uint64_t data = mmio_read64(EMEX64_8042_BASE + EMEX64_8042_DATA);

        /* skip mouse */
        if(is_mouse)
        {
            continue;
        }

        verbosef("[%T:PS2IO] keyboard press detected: 0x%llx\n", data);
    }
}

void keyboard_interrupt_init(void)
{
    interrupt_register_handler(EMEX64_IC_IRQ_8042, ps2_interrupt_handler);
}
