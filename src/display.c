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

#include <fw.h>
#include <config.h>
#include <io/pcie.h>
#include <io/uart.h>
#include <display.h>
#include <build_version.h>
#include <string.h>
#include <gui.h>
#include <firebloom.h>

static uint64_t __display_cfg = 0;
static uint64_t display_get_cfg(void)
{
    if(__display_cfg != 0)
    {
        return __display_cfg;
    }

    if((mmio_read64(PCIE_RC_BASE + PCIE_RC_REG_ID) & 0xFFFFFFFF) != PCIE_RC_ID_MAGIC)
    {
        return 0;
    }

    uint64_t ecam = mmio_read64(PCIE_RC_BASE + PCIE_RC_REG_ECAM_BASE);
    for(uint64_t dev = 0; dev < 32; dev++)
    {
        uint64_t cfg = ecam + (dev << 16);
        if((mmio_read64(cfg + PCIE_CFG_ID) & 0xFFFFFFFF) == GPU_PCI_ID)
        {
            __display_cfg = cfg;
            return cfg;
        }
    }

    return 0;
}

static uint64_t __display_bar = 0;
static uint64_t display_get_bar(void)
{
    if(__display_bar != 0)
    {
        return __display_bar;
    }

    uint64_t cfg = display_get_cfg();
    if(!cfg)
    {
        return 0;
    }

    __display_bar = mmio_read64(cfg + PCIE_CFG_BAR(0));
    return __display_bar;
}

int display_init(void)
{
    /* are we looking at PCIe Root Complex? >~< */
    if((mmio_read64(PCIE_RC_BASE + PCIE_RC_REG_ID) & 0xFFFFFFFF) != PCIE_RC_ID_MAGIC)
    {
        /* huh? where PCIe?? */
        return 0;
    }

    uint64_t cfg = display_get_cfg();
    if(cfg == 0)
    {
        return 0;
    }

    uint64_t bar = display_get_bar();
    mmio_write64(cfg + PCIE_CFG_BAR(0), bar);
    mmio_write64(cfg + PCIE_CFG_CONTROL, PCIE_CONTROL_MEM | PCIE_CONTROL_MASTER);
    gui.gpu = bar;

    /* a monitor on the DisplayPort connector? */
    if(!(mmio_read64(bar + GPU_DP_STATUS) & GPU_DP_HPD))
    {
        return 0;
    }
    mmio_write64(bar + GPU_DP_LINK, 1);
    mmio_write64(bar + GPU_DP_AUX_ADDR, GPU_AUX_EDID + 54);
    uint64_t dtd = mmio_read64(bar + GPU_DP_AUX_DATA);
    uint64_t width = ((dtd >> 16) & 0xFF) | ((dtd >> 36) & 0xF) << 8;
    uint64_t height = ((dtd >> 40) & 0xFF) | (dtd >> 60) << 8;
    if(width == 0 || height == 0)
    {
        width = 640;
        height = 480;
    }

    width &= ~7UL;

    uint64_t fb = (mmio_read64(EMEX64_MC_REG_SIZE) - width * height) & ~(EMEX64_PAGE_SIZE - 1);
    memset((void *)fb, 0, width * height);

    mmio_write64(bar + GPU_SCAN_BASE, fb);
    mmio_write64(bar + GPU_SCAN_WIDTH, width);
    mmio_write64(bar + GPU_SCAN_HEIGHT, height);
    mmio_write64(bar + GPU_SCAN_STRIDE, width);
    mmio_write64(bar + GPU_SCAN_FORMAT, GPU_FORMAT_I8);
    mmio_write64(bar + GPU_SCAN_CTRL, 1);

    size_t fb_bytes = (size_t)(gui.height * gui.stride * sizeof(uint32_t));
    gui.fb = FB_FORGE_MMIO(uint8_t, fb, fb_bytes);
    gui.width = (uint16_t)width;
    gui.height = (uint16_t)height;
    gui.stride = (uint16_t)width;
    return 1;
}

void display_get_fb(uint64_t *fb_base,
                    uint64_t *fb_size)
{
    uint64_t display_bar_intern = display_get_bar();
    if(display_bar_intern == 0)
    {
        return;
    }

    if(fb_base)
    {
        *fb_base = display_bar_intern ? mmio_read64(display_bar_intern + GPU_SCAN_BASE) : 0;
    }
    if(fb_size)
    {
        *fb_size = display_bar_intern ? mmio_read64(display_bar_intern + GPU_SCAN_STRIDE) * mmio_read64(display_bar_intern + GPU_SCAN_HEIGHT) : 0;
    }
}
