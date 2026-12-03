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

#ifndef EBOOT_IO_USB_H
#define EBOOT_IO_USB_H

#include <fw.h>
#include <io/pcie.h>

/* USB is a waste of ur time */

#define USB_PCI_CLASS               0x0C03E6

#define USB_REG_CAP                 0x00
#define USB_REG_CMD                 0x08
#define USB_REG_STS                 0x10
#define USB_REG_TDLIST              0x18
#define USB_REG_DOORBELL            0x20
#define USB_REG_ERROR               0x28
#define USB_CMD_RUN                 (1UL << 0)
#define USB_CMD_RESET               (1UL << 1)

#define USB_PORT_BASE(p)            (0x100 + (p) * 0x20)
#define USB_PORTSC                  0x00
#define USB_PORTCTL                 0x08
#define USB_PORTSC_CONNECTED        (1UL << 0)
#define USB_PORTSC_ENABLED          (1UL << 1)
#define USB_PORTCTL_RESET           (1UL << 0)
#define USB_PORTCTL_DISABLE         (1UL << 1)
#define USB_PORTCTL_CLEAR_CHANGE    (1UL << 2)

#define USB_TD_CONTROL              1
#define USB_TD_BULK_IN              2
#define USB_TD_BULK_OUT             3
#define USB_TD_STATUS_DONE          (1UL << 0)
#define USB_TD_STATUS_ERROR         (1UL << 1)

/* completion codes */
#define USB_OK                      0
#define USB_ERR_STALL               1
#define USB_ERR_NO_RESPONSE         2
#define USB_ERR_BAD_TD              3
#define USB_ERR_DMA                 4
#define USB_ERR_BABBLE              5
#define USB_ERR_NAK                 6
#define USB_ERR_TIMEOUT             7

/* standard requests and descriptors */
#define USB_DIR_IN                  0x80
#define USB_REQ_CLEAR_FEATURE       0x01
#define USB_REQ_SET_ADDRESS         0x05
#define USB_REQ_GET_DESCRIPTOR      0x06
#define USB_REQ_SET_CONFIGURATION   0x09
#define USB_DT_DEVICE               1
#define USB_DT_CONFIG               2
#define USB_DT_STRING               3
#define USB_DT_INTERFACE            4
#define USB_DT_ENDPOINT             5

#define USB_MAX_DEVICES             16

/* one transfer descriptor (64 bytes) */
struct usb_td {
    uint64_t type;
    uint64_t target;
    uint64_t setup;
    uint64_t buffer;
    uint64_t length;
    volatile uint64_t status;
    volatile uint64_t actual;
    uint64_t reserved;
};

struct usb_hc {
    struct pcie_dev *pci;
    struct usb_td *tds;
    int ports;
};

struct usb_device {
    struct usb_hc *hc;
    int port;
    uint8_t address;
    uint8_t speed;
    uint16_t vendor, product;
    uint8_t config_value;
    char name[64];
    uint8_t if_number, if_class, if_subclass, if_protocol;
    uint8_t ep_in, ep_out;
};

int usb_init(void);
int usb_control(struct usb_device *dev, uint8_t type, uint8_t request, uint16_t value, uint16_t index, uint16_t length, void *data, uint64_t *actual);
int usb_bulk(struct usb_device *dev, uint8_t ep, int in, void *data, uint64_t length, uint64_t *actual);
int usb_clear_halt(struct usb_device *dev, uint8_t ep_address);
const char *usb_strerror(int err);

#endif /* EBOOT_IO_USB_H */
