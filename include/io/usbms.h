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

#ifndef EBOOT_IO_USBMS_H
#define EBOOT_IO_USBMS_H

#include <fw.h>
#include <io/usb.h>
#include <io/blk.h>

#define USBMS_MAX_DISKS     8
#define USBMS_ERR_FAILED    0x10
#define USBMS_ERR_PHASE     0x11
#define USBMS_ERR_CSW       0x12

struct usbms_disk {
    struct blkdev blk;
    struct usb_device *dev;
    uint32_t tag;
    uint32_t block_size;
    uint64_t blocks;
    uint8_t sense_key, asc, ascq;
    char vendor[9];
    char product[17];
};

int usbms_probe(struct usb_device *dev);

#endif /* EBOOT_IO_USBMS_H */
