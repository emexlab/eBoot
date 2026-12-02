/*
 * SPDX-License-Identifier: LicenseRef-EPSL-1.2
 *
 * Copyright (C) 2026 emexlab
 *
 * This file is part of emexOS.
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

#include <config.h>
#include <fw.h>
#include <build_version.h>
#include <io/pcie.h>
#include <io/uart.h>
#include <display.h>
#include <put.h>

u64 gui_fb;
u16 gui_width;
u16 gui_height;
u64 display_bar;

static put_fn putc_fn = NULL;

static void putc_uart(int c)
{
    uart_putc((char)c);
}

void fw_putc(int c)
{
    if(putc_fn == NULL)
    {
        putc_uart(c);
        return;
    }
    putc_fn(c);
}

void fw_puts(const char *s)
{
    while(*s)
    {
        fw_putc(*s++);
    }
}

#if !__SecureROM__

void put_set(put_fn fn)
{
    putc_fn = fn;
}

#endif /* !__SecureROM__ */
