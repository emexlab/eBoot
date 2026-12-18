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

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <libimg4pq/img4.h>
#include <loader/root.h>
#include <fw.h>
#include <io/udc.h>
#include <nvram.h>
#include <EmexToolchain/Boot/e64boot.h>
#include <build_version.h>
#include <stdio.h>
#include <string.h>
#include <banner.h>
#include <syscfg.h>

#ifndef EMEX64_UDC_BASE
#define EMEX64_UDC_BASE             (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 32))
#endif /* EMEX64_UDC_BASE */

#define UDC_REG_CTRL                0x00
#define UDC_REG_STATUS              0x08
#define UDC_REG_IRQ_STAT            0x10
#define UDC_REG_IRQ_MASK            0x18
#define UDC_REG_DEV_ADDR            0x20
#define UDC_REG_SETUP               0x28

#define UDC_REG_EP0_CTRL            0x30
#define UDC_REG_EP0_DMA             0x38
#define UDC_REG_EP0_LEN             0x40
#define UDC_REG_EP0_STAT            0x48

#define UDC_CTRL_RUN                (1ULL << 0)
#define UDC_CTRL_SOFT_RESET         (1ULL << 1)

#define UDC_IRQ_BUS_RESET           (1ULL << 0)
#define UDC_IRQ_SETUP_PKT           (1ULL << 1)
#define UDC_IRQ_EP0_DONE            (1ULL << 2)
#define UDC_IRQ_EP_OUT_DONE         (1ULL << 3)
#define UDC_IRQ_EP_IN_DONE          (1ULL << 4)

#define UDC_EP_START                (1ULL << 0)
#define UDC_EP_DIR_IN               (1ULL << 1)
#define UDC_EP_STALL                (1ULL << 2)

#define USB_REQ_GET_STATUS          0x00
#define USB_REQ_CLEAR_FEATURE       0x01
#define USB_REQ_SET_FEATURE         0x03
#define USB_REQ_SET_ADDRESS         0x05
#define USB_REQ_GET_DESCRIPTOR      0x06
#define USB_REQ_GET_CONFIGURATION   0x08
#define USB_REQ_SET_CONFIGURATION   0x09
#define USB_REQ_GET_INTERFACE       0x0A
#define USB_REQ_SET_INTERFACE       0x0B

#define USB_DESC_DEVICE             0x01
#define USB_DESC_CONFIGURATION      0x02
#define USB_DESC_STRING             0x03

#define DFU_DETACH                  0x00
#define DFU_DNLOAD                  0x01
#define DFU_UPLOAD                  0x02
#define DFU_GETSTATUS               0x03
#define DFU_CLRSTATUS               0x04
#define DFU_GETSTATE                0x05
#define DFU_ABORT                   0x06

#define DFU_STATE_APP_IDLE          0
#define DFU_STATE_APP_DETACH        1
#define DFU_STATE_IDLE              2
#define DFU_STATE_DNLOAD_SYNC       3
#define DFU_STATE_DNBUSY            4
#define DFU_STATE_DNLOAD_IDLE       5
#define DFU_STATE_MANIFEST_SYNC     6
#define DFU_STATE_MANIFEST          7
#define DFU_STATE_MANIFEST_WAIT_RST 8
#define DFU_STATE_UPLOAD_IDLE       9
#define DFU_STATE_ERROR             10

#define DFU_STATUS_OK               0x00
#define DFU_STATUS_ERR_TARGET       0x01
#define DFU_STATUS_ERR_VERIFY       0x07
#define DFU_STATUS_ERR_ADDRESS      0x08
#define DFU_STATUS_ERR_STALLEDPKT   0x0F

#define DFU_XFER_SIZE               2048

static inline uint64_t udc_read(uint64_t reg)
{
    return mmio_read64(EMEX64_UDC_BASE + reg);
}

static inline void udc_write(uint64_t reg,
                             uint64_t val)
{
    mmio_write64(EMEX64_UDC_BASE + reg, val);
}

static void udc_memcpy(void *dst,
                       const void *src,
                       size_t n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for(size_t i = 0; i < n; i++)
    {
        d[i] = s[i];
    }
}

/* Apple Mobile Device (DFU Mode) Descriptors */
static const uint8_t dfu_device_desc[18] = {
    18,                         /* bLength */
    USB_DESC_DEVICE,            /* bDescriptorType */
    0x00, 0x02,                 /* bcdUSB = 2.00 */
    0x00,                       /* bDeviceClass */
    0x00,                       /* bDeviceSubClass */
    0x00,                       /* bDeviceProtocol */
    64,                         /* bMaxPacketSize0 */
    0xAC, 0x05,                 /* idVendor = 0x05AC (Apple Inc. (has to be)) */
    0x27, 0x12,                 /* idProduct = 0x1227 (DFU Mode) */
    0x00, 0x00,                 /* bcdDevice */
    1,                          /* iManufacturer */
    2,                          /* iProduct */
    3,                          /* iSerialNumber */
    1,                          /* bNumConfigurations */
};

static const uint8_t dfu_config_desc[27] = {
    9,                          /* bLength */
    USB_DESC_CONFIGURATION,     /* bDescriptorType */
    27, 0,                      /* wTotalLength = 27 */
    1,                          /* bNumInterfaces */
    1,                          /* bConfigurationValue */
    0,                          /* iConfiguration */
    0x80,                       /* bmAttributes (Bus Powered) */
    250,                        /* bMaxPower (500 mA) */
    9,                          /* bLength */
    0x04,                       /* bDescriptorType (INTERFACE) */
    0,                          /* bInterfaceNumber */
    0,                          /* bAlternateSetting */
    0,                          /* bNumEndpoints (EP0 only) */
    0xFE,                       /* bInterfaceClass (Application Specific) */
    0x01,                       /* bInterfaceSubClass (Device Firmware Upgrade) */
    0x02,                       /* bInterfaceProtocol (DFU Mode) */
    0,                          /* iInterface */
    9,                          /* bLength */
    0x21,                       /* bDescriptorType (DFU FUNCTIONAL) */
    0x0B,                       /* bmAttributes: WillDetach | ManifestationTolerant | CanDnload */
    0xFF, 0x00,                 /* wDetachTimeout = 255 ms */
    0x00, 0x08,                 /* wTransferSize = 2048 bytes */
    0x1A, 0x01,                 /* bcdDFUVersion = 1.1a */
};

static const uint8_t usb_langid_desc[4] = {
    4, USB_DESC_STRING, 0x09, 0x04
};

static uint8_t *ep0_dma_buf;

static bool ep0_wait_done(void)
{
    while(!(udc_read(UDC_REG_IRQ_STAT) & UDC_IRQ_EP0_DONE))
    {
        if(udc_read(UDC_REG_IRQ_STAT) & UDC_IRQ_BUS_RESET)
        {
            return false;
        }
    }
    udc_write(UDC_REG_IRQ_STAT, UDC_IRQ_EP0_DONE);
    return !(udc_read(UDC_REG_IRQ_STAT) & UDC_IRQ_BUS_RESET);
}

static bool ep0_send(const void *data,
                     uint16_t len,
                     uint16_t wLength)
{
    uint16_t xfer = len < wLength ? len : wLength;
    if(xfer > 0 && data != NULL)
    {
        udc_memcpy(ep0_dma_buf, data, xfer);
    }
    udc_write(UDC_REG_EP0_DMA, (uint64_t)(uintptr_t)ep0_dma_buf);
    udc_write(UDC_REG_EP0_LEN, xfer);
    udc_write(UDC_REG_EP0_CTRL, UDC_EP_START | UDC_EP_DIR_IN);
    return ep0_wait_done();
}

static bool ep0_recv(void *dst,
                     uint16_t len)
{
    udc_write(UDC_REG_EP0_DMA, (uint64_t)(uintptr_t)dst);
    udc_write(UDC_REG_EP0_LEN, len);
    udc_write(UDC_REG_EP0_CTRL, UDC_EP_START);
    return ep0_wait_done() && udc_read(UDC_REG_EP0_LEN) == len;
}

static void ep0_stall(void)
{
    udc_write(UDC_REG_EP0_CTRL, UDC_EP_STALL);
    ep0_wait_done();
}

static uint16_t build_utf16_string(uint8_t *out,
                                   const char *ascii)
{
    uint16_t n = 0;
    while(n < 120 && ascii[n] != '\0')
    {
        out[2 + n * 2] = (uint8_t)ascii[n];
        out[3 + n * 2] = 0x00;
        n++;
    }
    uint16_t total = (uint16_t)(2 + n * 2);
    out[0] = (uint8_t)total;
    out[1] = USB_DESC_STRING;
    return total;
}

static size_t append_str(char *buf,
                         size_t pos,
                         const char *s)
{
    while(*s && pos < 120)
    {
        buf[pos++] = *s++;
    }
    return pos;
}

static void format_serial_string(char *buf,
                                 uint64_t ecid,
                                 uint16_t cpid,
                                 udc_serial_configuration_t config)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t pos = 0;

    pos = append_str(buf, pos, "CPID:");
    for(int shift = 12; shift >= 0; shift -= 4)
    {
        if(pos < 120)
        {
            buf[pos++] = hex[(cpid >> shift) & 0xFU];
        }
    }

    pos = append_str(buf, pos, " CPRV:10 CPFM:03 SCEP:01 BDID:02 ECID:");
    for(int shift = 60; shift >= 0; shift -= 4)
    {
        if(pos < 120)
        {
            buf[pos++] = hex[(ecid >> shift) & 0xFULL];
        }
    }

    pos = append_str(buf, pos, config.srtg ? " IBFL:3C SRTG:[" EBOOT_BUILD_TAG "]" : " IBFL:3C");
    buf[pos] = '\0';

    if(config.srnm)
    {
        const char *serial_number = syscfg_get_srnm();
        if(serial_number != NULL)
        {
            /*
             * the other low level primitives shall
             * be outdated for snprintf anyways.
             */
            size_t remaining = 121 - pos;
            snprintf(buf + pos, remaining, " SRNM:[%s]", serial_number);
        }
    }
}

static void format_nonce_string(char *buf)
{
    static const char hex[] = "0123456789ABCDEF";
    uint8_t nonce[EMEX64_NVRAM_NONCE_BYTES];

    nvram_read_nonce(nonce);

    memcpy(buf, "NONC:", 5);

    size_t pos = 5;
    for(int i = 0; i < EMEX64_NVRAM_NONCE_BYTES; i++)
    {
        buf[pos++] = hex[nonce[i] >> 4];
        buf[pos++] = hex[nonce[i] & 0xF];
    }

    buf[pos] = '\0';
}

/* DFU State Machine */
static struct {
    uint8_t state;
    uint8_t status;
    uint8_t usb_config;
    uint8_t *buf;
    uint64_t capacity;
    uint64_t offset;
    bool manifest_ready;
} dfu;

static void dfu_reset_state(void)
{
    dfu.state = DFU_STATE_IDLE;
    dfu.status = DFU_STATUS_OK;
    dfu.offset = 0;
    dfu.manifest_ready = false;
}

static void handle_get_descriptor(uint16_t wValue,
                                  uint16_t wLength,
                                  udc_serial_configuration_t config)
{
    uint8_t desc_type = (uint8_t)(wValue >> 8);
    uint8_t desc_idx = (uint8_t)(wValue & 0xFF);
    uint8_t str_desc[256];
    switch(desc_type)
    {
        case USB_DESC_DEVICE:
            ep0_send(dfu_device_desc, sizeof(dfu_device_desc), wLength);
            break;
        case USB_DESC_CONFIGURATION:
            ep0_send(dfu_config_desc, sizeof(dfu_config_desc), wLength);
            break;
        case USB_DESC_STRING:
            if(desc_idx == 0)
            {
                ep0_send(usb_langid_desc, sizeof(usb_langid_desc), wLength);
            }
            else if(desc_idx == 1)
            {
                char nonce[5 + EMEX64_NVRAM_NONCE_BYTES * 2 + 1];
                format_nonce_string(nonce);
                uint16_t len = build_utf16_string(str_desc, nonce);
                ep0_send(str_desc, len, wLength);
            }
            else if(desc_idx == 2)
            {
                uint16_t len = build_utf16_string(str_desc, "emexLabs Mobile Device (DFU Mode)");
                ep0_send(str_desc, len, wLength);
            }
            else if(desc_idx == 3)
            {
                char serial[121];
                format_serial_string(serial, img4_this_device.ecid, (uint16_t)img4_this_device.chip, config);
                uint16_t len = build_utf16_string(str_desc, serial);
                ep0_send(str_desc, len, wLength);
            }
            else
            {
                ep0_stall();
            }
            break;
        default:
            ep0_stall();
            break;
    }
}

static void handle_dfu_request(uint8_t bmRequestType,
                               uint8_t bRequest,
                               uint16_t /* wValue */,
                               uint16_t wLength)
{
    if(bmRequestType == 0x21)
    {
        switch(bRequest)
        {
            case DFU_DETACH:
                ep0_send(NULL, 0, 0);
                break;
            case DFU_DNLOAD:
                if(wLength == 0)
                {
                    if(dfu.offset == 0)
                    {
                        dfu.status = DFU_STATUS_ERR_TARGET;
                        dfu.state = DFU_STATE_ERROR;
                        ep0_stall();
                        return;
                    }
                    dfu.state = DFU_STATE_MANIFEST_SYNC;
                    ep0_send(NULL, 0, 0);
                }
                else
                {
                    if(wLength > DFU_XFER_SIZE || wLength > dfu.capacity - dfu.offset)
                    {
                        dfu.status = DFU_STATUS_ERR_ADDRESS;
                        dfu.state = DFU_STATE_ERROR;
                        ep0_stall();
                        return;
                    }
                    if(!ep0_recv(dfu.buf + dfu.offset, wLength))
                    {
                        dfu.status = DFU_STATUS_ERR_STALLEDPKT;
                        dfu.state = DFU_STATE_ERROR;
                        ep0_stall();
                        return;
                    }
                    dfu.offset += wLength;
                    dfu.state = DFU_STATE_DNLOAD_IDLE;
                    ep0_send(NULL, 0, 0);
                }
                break;
            case DFU_CLRSTATUS:
                dfu_reset_state();
                ep0_send(NULL, 0, 0);
                break;
            case DFU_ABORT:
                dfu_reset_state();
                ep0_send(NULL, 0, 0);
                break;
            default:
                ep0_stall();
                break;
        }
        return;
    }

    if(bmRequestType == 0xA1)
    {
        switch(bRequest)
        {
            case DFU_GETSTATUS:
            {
                if(dfu.state == DFU_STATE_MANIFEST_SYNC)
                {
                    dfu.state = DFU_STATE_MANIFEST;
                }
                else if(dfu.state == DFU_STATE_MANIFEST)
                {
                    dfu.state = DFU_STATE_MANIFEST_WAIT_RST;
                    dfu.manifest_ready = true;
                }
                uint8_t status_pkt[6] = {
                    dfu.status,
                    10, 0, 0,
                    dfu.state,
                    0
                };
                ep0_send(status_pkt, sizeof(status_pkt), wLength);
                break;
            }
            case DFU_GETSTATE:
                ep0_send(&dfu.state, 1, wLength);
                break;
            default:
                ep0_stall();
                break;
        }
        return;
    }

    ep0_stall();
}

static void handle_setup_packet(uint64_t setup,
                                udc_serial_configuration_t config)
{
    uint8_t bmRequestType = (uint8_t)(setup & 0xFF);
    uint8_t bRequest = (uint8_t)((setup >> 8) & 0xFF);
    uint16_t wValue = (uint16_t)((setup >> 16) & 0xFFFF);
    uint16_t wLength = (uint16_t)((setup >> 48) & 0xFFFF);

    if((bmRequestType & 0x7F) == 0x21)
    {
        handle_dfu_request(bmRequestType, bRequest, wValue, wLength);
        return;
    }

    switch(bRequest)
    {
        case USB_REQ_GET_STATUS:
        {
            uint8_t zero[2] = { 0, 0 };
            ep0_send(zero, sizeof(zero), wLength);
            break;
        }
        case USB_REQ_CLEAR_FEATURE:
        case USB_REQ_SET_FEATURE:
            ep0_send(NULL, 0, 0);
            break;
        case USB_REQ_SET_ADDRESS:
            ep0_send(NULL, 0, 0);
            udc_write(UDC_REG_DEV_ADDR, wValue & 0x7F);
            break;
        case USB_REQ_GET_DESCRIPTOR:
            handle_get_descriptor(wValue, wLength, config);
            break;
        case USB_REQ_GET_CONFIGURATION:
            ep0_send(&dfu.usb_config, 1, wLength);
            break;
        case USB_REQ_SET_CONFIGURATION:
            dfu.usb_config = (uint8_t)(wValue & 0xFF);
            ep0_send(NULL, 0, 0);
            break;
        case USB_REQ_GET_INTERFACE:
        {
            uint8_t alt = 0;
            ep0_send(&alt, 1, wLength);
            break;
        }
        case USB_REQ_SET_INTERFACE:
            ep0_send(NULL, 0, 0);
            break;
        default:
            ep0_stall();
            break;
    }
}

void udc_init(void)
{
    udc_write(UDC_REG_CTRL, UDC_CTRL_SOFT_RESET);
    udc_write(UDC_REG_IRQ_STAT, ~0ULL);
    udc_write(UDC_REG_IRQ_MASK, 0);
}

void udc_detach(void)
{
    udc_write(UDC_REG_CTRL, 0);
}

bool udc_dfu_run(uint64_t load_addr,
                 uint64_t max_size,
                 size_t *out_size,
                 udc_serial_configuration_t config)
{
    if(max_size <= 0x2000 || max_size > UINT64_MAX - load_addr)
    {
        printf("[%T:UDCIO] DFU: insufficient memory window\n");
        return false;
    }

    ep0_dma_buf = (uint8_t *)(uintptr_t)load_addr;
    dfu.buf = (uint8_t *)(uintptr_t)(load_addr + 0x1000);
    dfu.capacity = max_size - 0x1000;
    dfu.usb_config = 0;
    dfu_reset_state();
    udc_init();
    udc_write(UDC_REG_CTRL, UDC_CTRL_RUN);

    /* hello irecovery, it is me! */
    verbosef("[%T:UDCIO] waiting for USB DFU host (VID=0x05AC PID=0x1227 ECID=0x%llx)\n", (unsigned long long)img4_this_device.ecid);

    for(;;)
    {
        uint64_t irq = udc_read(UDC_REG_IRQ_STAT);
        if(irq & UDC_IRQ_BUS_RESET)
        {
            udc_write(UDC_REG_IRQ_STAT, UDC_IRQ_BUS_RESET);
            dfu_reset_state();
            dfu.usb_config = 0;
            continue;
        }
        if(irq & UDC_IRQ_SETUP_PKT)
        {
            uint64_t setup = udc_read(UDC_REG_SETUP);
            udc_write(UDC_REG_IRQ_STAT, UDC_IRQ_SETUP_PKT);
            handle_setup_packet(setup, config);
        }
        if(dfu.manifest_ready)
        {
            dfu.manifest_ready = false;

            size_t img4_len = (size_t)dfu.offset;
            if(img4_len > 16)
            {
                const uint8_t *sfx = dfu.buf + img4_len - 16;
                if(sfx[8] == 'U' && sfx[9] == 'F' && sfx[10] == 'D' && sfx[11] == 16)
                {
                    img4_len -= 16;
                }
            }

            verbosef("[%T:UDCIO] DFU download complete (%llu bytes, img4=%zu bytes)\n", (unsigned long long)dfu.offset, img4_len);
            udc_detach();

            /* shift payload down over ep0_dma_buf so caller sees it right at load_addr */
            memmove((void *)(uintptr_t)load_addr, dfu.buf, img4_len);
            if(out_size != 0)
            {
                *out_size = img4_len;
            }
            return true;
        }
    }
}


#if !__SecureROM__

#define UDC_EP_BASE(n)          (0x80 + ((uint64_t)(n) * 0x20))
#define UDC_REG_EP_CTRL(n)      (UDC_EP_BASE(n) + 0x00)
#define UDC_REG_EP_DMA(n)       (UDC_EP_BASE(n) + 0x08)
#define UDC_REG_EP_LEN(n)       (UDC_EP_BASE(n) + 0x10)
#define UDC_REG_EP_STAT(n)      (UDC_EP_BASE(n) + 0x18)
#define UDC_EP_ENABLE           (1ULL << 4)
#define RECOVERY_EP             4
#define RECOVERY_CONSOLE_EP     1
#define RECOVERY_CHUNK          0x8000UL
#define RECOVERY_EP0_SPACE      0x1000UL
#define RECOVERY_CONSOLE_DMA    0x200UL
#define RECOVERY_OVERHEAD       (RECOVERY_EP0_SPACE + RECOVERY_CONSOLE_DMA + RECOVERY_CHUNK)
#define RECOVERY_CMD_MAX        256
#define RECOVERY_CONSOLE_CAP    2048

static const uint8_t recovery_device_desc[] = {
    18, USB_DESC_DEVICE, 0x00, 0x02, 0, 0, 0, 64,
    0xAC, 0x05, 0x81, 0x12, 0x00, 0x00, 1, 2, 3, 1
};

static const uint8_t recovery_config_desc[] = {
    9, USB_DESC_CONFIGURATION, 50, 0, 2, 1, 0, 0x80, 250,
    9, 0x04, 0, 0, 1, 0xFF, 0xFF, 0xFF, 0,
    7, 0x05, 0x04, 0x02, 0x00, 0x02, 0,
    9, 0x04, 1, 0, 0, 0xFF, 0xFF, 0xFF, 0,
    9, 0x04, 1, 1, 1, 0xFF, 0xFF, 0xFF, 0,
    7, 0x05, 0x81, 0x02, 0x00, 0x02, 0
};

static struct {
    uint8_t *tx_dma;
    char ring[RECOVERY_CONSOLE_CAP];
    size_t head;
    size_t tail;
    bool open;
    bool armed;
    int sink_idx;
} recovery_console;

static void udc_console_putc(int c);

struct put_sink udc_console_sink = {
    .fn = udc_console_putc,
    .always = false,
};

static void recovery_console_arm(void)
{
    if(!recovery.config || !recovery_console.open || recovery_console.armed)
    {
        return;
    }

    size_t avail = recovery_console.head - recovery_console.tail;
    if(avail == 0)
    {
        return;
    }

    size_t n = avail < RECOVERY_CONSOLE_DMA ? avail : RECOVERY_CONSOLE_DMA;
    for(size_t i = 0; i < n; i++)
    {
        recovery_console.tx_dma[i] = (uint8_t)recovery_console.ring[(recovery_console.tail + i) % RECOVERY_CONSOLE_CAP];
    }
    recovery_console.tail += n;
    recovery_console.armed = true;

    udc_write(UDC_REG_EP_DMA(RECOVERY_CONSOLE_EP), (uint64_t)(uintptr_t)recovery_console.tx_dma);
    udc_write(UDC_REG_EP_LEN(RECOVERY_CONSOLE_EP), n);
    udc_write(UDC_REG_EP_CTRL(RECOVERY_CONSOLE_EP), UDC_EP_ENABLE | UDC_EP_START | UDC_EP_DIR_IN);
}

static void recovery_console_done(void)
{
    udc_write(UDC_REG_IRQ_STAT, UDC_IRQ_EP_IN_DONE);
    recovery_console.armed = false;
    recovery_console_arm();
}

static void udc_console_write(const char *s, size_t len)
{
    for(size_t i = 0; i < len; i++)
    {
        if(recovery_console.head - recovery_console.tail >= RECOVERY_CONSOLE_CAP)
        {
            recovery_console.tail++;
        }
        recovery_console.ring[recovery_console.head % RECOVERY_CONSOLE_CAP] = s[i];
        recovery_console.head++;
    }
    recovery_console_arm();
}

static void udc_console_puts(const char *s)
{
    if(s != NULL)
    {
        udc_console_write(s, strlen(s));
    }
}

static void udc_console_putc(int c)
{
    static char tag[64];
    static size_t len = 0;
    static bool line_start = true;
    static bool skip_space = false;

    char cc = (char)c;

    if(skip_space)
    {
        skip_space = false;
        if(cc == ' ')
        {
            return;
        }
    }
    if(line_start && cc == '[')
    {
        len = 0;
        tag[len++] = cc;
        line_start = false;
        return;
    }
    if(len != 0)
    {
        tag[len++] = cc;
        if(cc == ']')
        {
            bool is_tag = (len >= 6 && memcmp(tag, "[eBEC", 5) == 0 && (tag[5] == ':' || tag[5] == ']')) || (len >= 6 && memcmp(tag, "[eBSS", 5) == 0 && (tag[5] == ':' || tag[5] == ']')) || (len >= 7 && memcmp(tag, "[eBoot", 6) == 0 && (tag[6] == ':' || tag[6] == ']'));
            if(is_tag)
            {
                skip_space = true;
            }
            else
            {
                udc_console_write(tag, len);
            }
            len = 0;
        }
        else if(cc == '\n' || len == sizeof(tag))
        {
            udc_console_write(tag, len);
            len = 0;
            line_start = (cc == '\n');
        }
        return;
    }
    udc_console_write(&cc, 1);
    line_start = (cc == '\n');
}

static void recovery_queue_motd(void)
{
    const char *banner = banner_get_str(kEBootStageEBEC);
    udc_console_puts("\n");
    udc_console_puts(banner ? banner : "(null)\n");
    udc_console_puts("\n");
}

static bool recovery_equal(const char *a,
                           const char *b)
{
    while(*a && *a == *b)
    {
        a++;
        b++;
    }
    return *a == *b;
}

static void recovery_arm(void)
{
    if(!recovery.config || !recovery.active || recovery.failed || recovery.armed)
    {
        return;
    }

    udc_write(UDC_REG_EP_DMA(RECOVERY_EP), (uint64_t)(uintptr_t)recovery.chunk);
    udc_write(UDC_REG_EP_LEN(RECOVERY_EP), RECOVERY_CHUNK);
    recovery.armed = true;
    udc_write(UDC_REG_EP_CTRL(RECOVERY_EP), UDC_EP_ENABLE | UDC_EP_START);
}

static void recovery_bulk_done(void)
{
    uint64_t count = udc_read(UDC_REG_EP_LEN(RECOVERY_EP));
    udc_write(UDC_REG_IRQ_STAT, UDC_IRQ_EP_OUT_DONE);
    if(!recovery.armed)
    {
        return;
    }
    recovery.armed = false;

    if(!recovery.active || recovery.failed || count > RECOVERY_CHUNK || count > recovery.capacity - recovery.size)
    {
        recovery.failed = true;
        recovery.size = 0;
        udc_write(UDC_REG_EP_CTRL(RECOVERY_EP), 0);
        printf("[%T:UDCIO] recovery upload exceeded its memory window\n");
        return;
    }

    udc_memcpy(recovery.image + recovery.size, recovery.chunk, (size_t)count);
    recovery.size += (size_t)count;
    recovery_arm();
}

static void recovery_console_reset(void)
{
    udc_write(UDC_REG_EP_CTRL(RECOVERY_CONSOLE_EP), 0);
    udc_write(UDC_REG_IRQ_STAT, UDC_IRQ_EP_IN_DONE);
    recovery_console.open = false;
    recovery_console.armed = false;
}

static void recovery_reset(void)
{
    udc_write(UDC_REG_EP_CTRL(RECOVERY_EP), 0);
    udc_write(UDC_REG_IRQ_STAT, UDC_IRQ_EP_OUT_DONE);
    recovery.active = false;
    recovery.failed = false;
    recovery.armed = false;
    recovery.size = 0;
    recovery.reply[0] = '\0';
    recovery.reply_len = 0;
}

static void recovery_descriptor(uint16_t value,
                                uint16_t length)
{
    switch(value >> 8)
    {
        case USB_DESC_DEVICE:
            ep0_send(recovery_device_desc, sizeof(recovery_device_desc), length);
            break;
        case USB_DESC_CONFIGURATION:
            ep0_send(recovery_config_desc, sizeof(recovery_config_desc), length);
            break;
        case USB_DESC_STRING:
            if((value & 0xFF) == 2)
            {
                uint8_t desc[256];
                uint16_t n = build_utf16_string(desc, "emex64 (Recovery Mode)");
                ep0_send(desc, n, length);
            }
            else
            {
                handle_get_descriptor(value, length, (udc_serial_configuration_t){ .srtg = false, .srnm = true });
            }
            break;
        default:
            ep0_stall();
            break;
    }
}

static void recovery_setup(uint64_t setup)
{
    uint8_t type = (uint8_t)setup;
    uint8_t request = (uint8_t)(setup >> 8);
    uint16_t value = (uint16_t)(setup >> 16);
    uint16_t index = (uint16_t)(setup >> 32);
    uint16_t length = (uint16_t)(setup >> 48);

    /* libirecovery sends this before each bulk upload */
    if(type == 0x41 && request == 0 && !value && !index && !length && recovery.config)
    {
        recovery_reset();
        recovery.active = true;
        recovery_arm();
        ep0_send(NULL, 0, 0);
        return;
    }

    if(type == 0xC0 && request == 0 && !value && !index && recovery.config)
    {
        ep0_send(recovery.reply, recovery.reply_len, length);
        return;
    }

    if(type == 0x40 && (request == 0 || request == 1) && !value && !index && recovery.config)
    {
        char cmd[RECOVERY_CMD_MAX];
        if(!length || length > sizeof(cmd) || !ep0_recv(ep0_dma_buf, length))
        {
            ep0_stall();
            return;
        }
        udc_memcpy(cmd, ep0_dma_buf, length);
        if(cmd[length - 1] != '\0')
        {
            ep0_stall();
            return;
        }
        for(size_t i = 0; i + 1 < length; i++)
        {
            if((unsigned char)cmd[i] < 0x20 || (unsigned char)cmd[i] > 0x7E)
            {
                ep0_stall();
                return;
            }
        }
        if(udc_read(UDC_REG_IRQ_STAT) & UDC_IRQ_EP_OUT_DONE)
        {
            recovery_bulk_done();
        }
        if(udc_read(UDC_REG_IRQ_STAT) & UDC_IRQ_BUS_RESET)
        {
            return;
        }

        recovery.reply[0] = '\0';
        recovery.reply_len = 0;

        int rc = 0;
        if(recovery_equal(cmd, "status"))
        {
            printf("[%T:UDCIO] upload: %zu bytes, failed=%d\n", recovery.size, (int)recovery.failed);
        }
        else if(recovery.failed || !recovery.command)
        {
            rc = -1;
        }
        else
        {
            recovery.active = false;
            udc_write(UDC_REG_EP_CTRL(RECOVERY_EP), 0);
            recovery.armed = false;
            rc = recovery.command(cmd, recovery.image, recovery.size, recovery.reply, sizeof(recovery.reply), recovery.opaque);
        }

        if(rc < 0 || rc > 1)
        {
            printf("[%T:UDCIO] recovery command rejected\n");
            ep0_stall();
        }
        else
        {
            if(recovery.reply[0] != '\0')
            {
                size_t len = 0;
                while(len < sizeof(recovery.reply) - 1 && recovery.reply[len] != '\0')
                {
                    len++;
                }
                recovery.reply[len] = '\0';
                recovery.reply_len = (uint16_t)(len + 1);
            }

            if(ep0_send(NULL, 0, 0) && rc == 1)
            {
                recovery.leave = true;
            }
        }
        return;
    }

    if((type & 0x60) != 0)
    {
        ep0_stall();
        return;
    }
    switch(request)
    {
        case USB_REQ_GET_DESCRIPTOR:
            if(type == 0x80)
            {
                recovery_descriptor(value, length);
            }
            else
            {
                ep0_stall();
            }
            break;
        case USB_REQ_SET_CONFIGURATION:
            if(type != 0 || index || length || value > 1)
            {
                ep0_stall();
                break;
            }
            recovery_reset();
            recovery_console_reset();
            recovery.config = (uint8_t)value;
            ep0_send(NULL, 0, 0);
            break;
        case USB_REQ_GET_CONFIGURATION:
            if(type == 0x80)
            {
                ep0_send(&recovery.config, 1, length);
            }
            else
            {
                ep0_stall();
            }
            break;
        case USB_REQ_SET_INTERFACE:
            if(type == 1 && !length && recovery.config && ((index == 0 && value == 0) || (index == 1 && value <= 1)))
            {
                if(ep0_send(NULL, 0, 0) && index == 1)
                {
                    if(value == 1)
                    {
                        recovery_console.open = true;
                        recovery_console_arm();
                    }
                    else
                    {
                        recovery_console_reset();
                    }
                }
            }
            else
            {
                ep0_stall();
            }
            break;
        case USB_REQ_GET_INTERFACE:
        {
            uint8_t alt = (index == 1 && recovery_console.open) ? 1 : 0;
            if(type == 0x81 && index <= 1 && recovery.config)
            {
                ep0_send(&alt, 1, length);
            }
            else
            {
                ep0_stall();
            }
            break;
        }
        case USB_REQ_SET_ADDRESS:
            if(type == 0 && !index && !length && value <= 127)
            {
                if(ep0_send(NULL, 0, 0))
                {
                    udc_write(UDC_REG_DEV_ADDR, value);
                }
            }
            else
            {
                ep0_stall();
            }
            break;
        case USB_REQ_GET_STATUS:
        {
            uint8_t status[2] = {0, 0};
            if(type & 0x80)
            {
                ep0_send(status, sizeof(status), length);
            }
            else
            {
                ep0_stall();
            }
            break;
        }
        default:
            ep0_stall();
            break;
    }
}

bool udc_recovery_run(uint64_t load_addr,
                      uint64_t max_size,
                      udc_recovery_command_fn command,
                      void *opaque)
{
    if(max_size <= RECOVERY_OVERHEAD || max_size > SIZE_MAX || max_size > UINT64_MAX - load_addr || (load_addr & 0xFFF))
    {
        return false;
    }

    ep0_dma_buf = (uint8_t *)(uintptr_t)load_addr;
    recovery_console.tx_dma = ep0_dma_buf + RECOVERY_EP0_SPACE;
    recovery_console.head = 0;
    recovery_console.tail = 0;
    recovery.chunk = recovery_console.tx_dma + RECOVERY_CONSOLE_DMA;
    recovery.image = recovery.chunk + RECOVERY_CHUNK;
    recovery.capacity = (size_t)(max_size - RECOVERY_OVERHEAD);
    recovery.config = 0;
    recovery.command = command;
    recovery.opaque = opaque;
    recovery.leave = false;

    udc_init();
    recovery_reset();
    recovery_console_reset();
    recovery_console.sink_idx = put_register(udc_console_sink);
    recovery_queue_motd();
    udc_write(UDC_REG_CTRL, UDC_CTRL_RUN);
    verbosef("[%T:UDCIO] USB recovery mode ready (PID=0x1281)\n");

    while(!recovery.leave)
    {
        uint64_t irq = udc_read(UDC_REG_IRQ_STAT);
        if(irq & UDC_IRQ_BUS_RESET)
        {
            recovery_reset();
            recovery_console_reset();
            recovery.config = 0;
            udc_write(UDC_REG_DEV_ADDR, 0);
            udc_write(UDC_REG_IRQ_STAT, UDC_IRQ_BUS_RESET);
            continue;
        }
        if(irq & UDC_IRQ_EP_OUT_DONE)
        {
            recovery_bulk_done();
        }
        if(irq & UDC_IRQ_EP_IN_DONE)
        {
            recovery_console_done();
        }
        if(irq & UDC_IRQ_SETUP_PKT)
        {
            uint64_t setup = udc_read(UDC_REG_SETUP);
            udc_write(UDC_REG_IRQ_STAT, UDC_IRQ_SETUP_PKT);
            recovery_setup(setup);
        }
    }

    recovery_reset();
    recovery_console_reset();
    if(recovery_console.sink_idx != PUT_REGISTERATION_FAILED)
    {
        put_unregister(recovery_console.sink_idx);
        recovery_console.sink_idx = -1;
    }
    udc_detach();
    return true;
}

#endif /* !__SecureROM__ */
