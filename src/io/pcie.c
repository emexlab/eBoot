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

#include <config.h>
#include <fw.h>
#include <io/pcie.h>
#include <stdio.h>
#include <config.h>

/* hacky, ik */
uint64_t gui_fb;
uint16_t gui_width;
uint16_t gui_height;
uint64_t display_bar;

static struct pcie_dev devices[PCIE_MAX_FOUND];
static int device_count;

static const char *class_name(uint32_t class_code)
{
    switch(class_code >> 8)
    {
        case 0x0106:
            return "SATA controller";
        case 0x0108:
            return "NVMe controller";
        case 0x0C03:
            return "USB controller";
        case 0x0200: /* eta wen */
            return "Ethernet controller";
        case 0x0300:
            return "display controller";
        case 0x0600: /* eta wen */
            return "host bridge";
        case 0x0604: /* eta wen */
            return "PCIe bridge";
    }
    switch(class_code >> 16)
    {
        case 0x01:
            return "mass storage controller";
        case 0x02: /* eta wen */
            return "network controller";
        case 0x03:
            return "display controller";
        case 0x0C: /* eta wen */
            return "serial bus controller";
    }
    return "device";
}

static void probe(uint64_t ecam,
                  uint8_t dev,
                  uint8_t fn,
                  uint64_t *next,
                  uint64_t end)
{
    uint64_t cfg = ecam + ((uint64_t)dev << 16) + ((uint64_t)fn << 13);
    uint64_t id = mmio_read64(cfg + PCIE_CFG_ID);
    struct pcie_dev *d;

    if((id & 0xFFFF) == 0xFFFF || device_count >= PCIE_MAX_FOUND)
    {
        return;
    }

    d = &devices[device_count++];
    d->bus = 0;
    d->dev = dev;
    d->fn = fn;
    d->cfg = cfg;
    d->vendor = (uint16_t)id;
    d->device = (uint16_t)(id >> 16);
    d->class_code = (uint32_t)((id >> 32) & 0xFFFFFF);
    d->revision = (uint8_t)(id >> 56);
    d->irq = mmio_read64(cfg + PCIE_CFG_IRQ);

    /*
     * some devices got already setup by the firmware's
     * assembly code.
     */
    uint64_t control = mmio_read64(cfg + PCIE_CFG_CONTROL);
    if(control & PCIE_CONTROL_MEM)
    {
        printf("[" __target_label__ ":PCIeIO] 00:%02x.%u %04x:%04x %s (class %06x)", dev, fn, d->vendor, d->device, class_name(d->class_code), d->class_code);
        if(d->irq != ~0UL)
        {
            printf(", irq %lu", d->irq);
        }
        printf(", set up already\n");
        for(int b = 0; b < PCIE_MAX_BARS; b++)
        {
            d->bar_size[b] = mmio_read64(cfg + PCIE_CFG_BAR_SIZE(b));
            d->bar[b] = d->bar_size[b] ? mmio_read64(cfg + PCIE_CFG_BAR(b)) : 0;
            if(d->bar_size[b])
            {
                printf("[" __target_label__ ":PCIeIO]        BAR%d: 0x%lx (", b, d->bar[b]);
                fw_put_size(d->bar_size[b]);
                printf(")\n");
            }
        }
        return;
    }

    mmio_write64(cfg + PCIE_CFG_CONTROL, 0);
    printf("[" __target_label__ ":PCIeIO] 00:%02x.%u %04x:%04x %s (class %06x)", dev, fn, d->vendor, d->device, class_name(d->class_code), d->class_code);
    if(d->irq != ~0UL)
    {
        printf(", irq %lu", d->irq);
    }
    printf("\n");

    for(int b = 0; b < PCIE_MAX_BARS; b++)
    {
        uint64_t size = mmio_read64(cfg + PCIE_CFG_BAR_SIZE(b));
        d->bar_size[b] = size;
        d->bar[b] = 0;
        if(size == 0)
        {
            continue;
        }

        /* naturally aligned allocation from the aperture */
        uint64_t base = (*next + size - 1) & ~(size - 1);
        if(base + size > end)
        {
            printf("[" __target_label__ ":PCIeIO]        BAR%d: no space left in the aperture\n", b);
            d->bar_size[b] = 0;
            continue;
        }
        *next = base + size;
        mmio_write64(cfg + PCIE_CFG_BAR(b), base);
        d->bar[b] = mmio_read64(cfg + PCIE_CFG_BAR(b));
        printf("[" __target_label__ ":PCIeIO]        BAR%d: 0x%lx (", b, d->bar[b]);
        fw_put_size(size);
        printf(")\n");
    }
}

#if !__SecureROM__

static void pcie_reset(void)
{
    uint64_t ecam = mmio_read64(PCIE_RC_BASE + PCIE_RC_REG_ECAM_BASE);
    for(uint64_t dev = 0; dev < 32; dev++)
    {
        for(uint64_t fn = 0; fn < 8; fn++)
        {
            uint64_t cfg = ecam + (dev << 16) + (fn << 13);
            uint64_t id = mmio_read64(cfg + PCIE_CFG_ID);
            if((id & 0xFFFF) == 0xFFFF)
            {
                continue;
            }

            if(display_bar != 0 && ((id >> 48) & 0xFF) == 0x03)
            {
                continue;
            }

            mmio_write64(cfg + PCIE_CFG_CONTROL, 0);
            for(int b = 0; b < PCIE_MAX_BARS; b++)
            {
                mmio_write64(cfg + PCIE_CFG_BAR(b), 0);
            }
        }
    }
}

#endif /* !__SecureROM__ */

int pcie_init(void)
{
    #if !__SecureROM__
    pcie_reset();
    #endif /* !__SecureROM__ */

    uint64_t id = mmio_read64(PCIE_RC_BASE + PCIE_RC_REG_ID);
    if((id & 0xFFFFFFFF) != PCIE_RC_ID_MAGIC)
    {
        printf("[" __target_label__ ":PCIeIO] no root complex\n");
        return -1;
    }

    uint64_t ecam = mmio_read64(PCIE_RC_BASE + PCIE_RC_REG_ECAM_BASE);
    uint64_t next = mmio_read64(PCIE_RC_BASE + PCIE_RC_REG_MMIO_BASE);
    uint64_t end = next + mmio_read64(PCIE_RC_BASE + PCIE_RC_REG_MMIO_SIZE);
    uint64_t aperture_end = end;

    /* the display controller's BAR is at the top already */
    if(display_bar != 0 && display_bar > next && display_bar < end)
    {
        end = display_bar;
    }

    printf("[" __target_label__ ":PCIeIO] root complex v%lu, config space 0x%lx, aperture 0x%lx-0x%lx\n", id >> 32, ecam, next, aperture_end - 1);

    device_count = 0;
    for(uint8_t dev = 0; dev < 32; dev++)
    {
        uint64_t id0 = mmio_read64(ecam + ((uint64_t)dev << 16) + PCIE_CFG_ID);
        if((id0 & 0xFFFF) == 0xFFFF)
        {
            continue;
        }
        probe(ecam, dev, 0, &next, end);

        /* multi function device? */
        if(mmio_read64(ecam + ((uint64_t)dev << 16) + PCIE_CFG_HEADER) & (1UL << 8))
        {
            for(uint8_t fn = 1; fn < 8; fn++)
            {
                probe(ecam, dev, fn, &next, end);
            }
        }
    }

    printf("[" __target_label__ ":PCIeIO] %d function(s) found\n", device_count);
    return device_count;
}

int pcie_count(void)
{
    return device_count;
}

struct pcie_dev *pcie_get(int index)
{
    return index >= 0 && index < device_count ? &devices[index] : NULL;
}

struct pcie_dev *pcie_find_class(uint32_t class_code,
                                 int nth)
{
    for(int i = 0; i < device_count; i++)
    {
        if(devices[i].class_code == class_code && nth-- == 0)
        {
            return &devices[i];
        }
    }
    return NULL;
}

void pcie_enable(struct pcie_dev *d,
                 uint64_t control)
{
    mmio_write64(d->cfg + PCIE_CFG_CONTROL, control);
}
