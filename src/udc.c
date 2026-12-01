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

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <loader/img4.h>
#include <loader/img4_root.h>
#include <fw.h>
#include <udc.h>
#include <EmexToolchain/Boot/e64boot.h>
#include <nvram.h>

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

#define NVRAM_BASE                  (EMEX64_MMIO_BASE + EMEX64_PAGE_SIZE * 11)
#define NVRAM_BYTES                 0x10000UL

static u8 nvram_buf[NVRAM_BYTES];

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

static void ep0_wait_done(void)
{
    while(!(udc_read(UDC_REG_IRQ_STAT) & UDC_IRQ_EP0_DONE))
    {
        if(udc_read(UDC_REG_IRQ_STAT) & UDC_IRQ_BUS_RESET)
        {
            return;
        }
    }
    udc_write(UDC_REG_IRQ_STAT, UDC_IRQ_EP0_DONE);
}

static void ep0_send(const void *data,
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
    ep0_wait_done();
}

static bool ep0_recv(void *dst,
                     uint16_t len)
{
    udc_write(UDC_REG_EP0_DMA, (uint64_t)(uintptr_t)dst);
    udc_write(UDC_REG_EP0_LEN, len);
    udc_write(UDC_REG_EP0_CTRL, UDC_EP_START);
    ep0_wait_done();
    return udc_read(UDC_REG_EP0_LEN) == len;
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
    while(ascii[n] != '\0' && n < 120)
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

static void format_serial_string(char *buf,
                                 uint64_t ecid)
{
    static const char hex[] = "0123456789ABCDEF";
    const char *prefix = "CPID:0640 CPRV:10 CPFM:03 SCEP:01 BDID:02 ECID:";
    const char *suffix = " IBFL:3C SRTG:[emex64si-1.0]";
    size_t pos = 0;

    while(*prefix)
    {
        buf[pos++] = *prefix++;
    }
    for(int shift = 60; shift >= 0; shift -= 4)
    {
        buf[pos++] = hex[(ecid >> shift) & 0xFULL];
    }
    while(*suffix)
    {
        buf[pos++] = *suffix++;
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
                                  uint16_t wLength)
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
                uint16_t len = build_utf16_string(str_desc, "Apple Inc.");
                ep0_send(str_desc, len, wLength);
            }
            else if(desc_idx == 2)
            {
                uint16_t len = build_utf16_string(str_desc, "Apple Mobile Device (DFU Mode)");
                ep0_send(str_desc, len, wLength);
            }
            else if(desc_idx == 3)
            {
                char serial[112];
                format_serial_string(serial, img4_this_device.ecid);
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
                               uint16_t wValue,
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
                    if(wLength > DFU_XFER_SIZE || dfu.offset + wLength > dfu.capacity)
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

static void handle_setup_packet(uint64_t setup)
{
    uint8_t bmRequestType = (uint8_t)(setup & 0xFF);
    uint8_t bRequest = (uint8_t)((setup >> 8) & 0xFF);
    uint16_t wValue = (uint16_t)((setup >> 16) & 0xFFFF);
    uint16_t wIndex = (uint16_t)((setup >> 32) & 0xFFFF);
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
            handle_get_descriptor(wValue, wLength);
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

static void read_boot_args(char *out,
                           u64 size)
{
    const char *value;
    size_t value_size, offset, length;
    u64 bytes = mmio_read64(NVRAM_BASE + NVRAM_BYTES);

    out[0] = 0;
    if(bytes == 0 || bytes > NVRAM_BYTES)
    {
        bytes = NVRAM_BYTES;
    }
    for(u64 i = 0; i + 8 <= bytes; i += 8)
    {
        *(u64 *)(nvram_buf + i) = mmio_read64(NVRAM_BASE + i);
    }

    if(nvram_common(nvram_buf, bytes, &offset, &length) != 0 ||
       nvram_get(nvram_buf + offset, length, "boot-args", &value, &value_size) != 0)
    {
        return;
    }
    if(value_size > size - 1)
    {
        value_size = size - 1;
    }
    fw_memcpy(out, value, value_size);
    out[value_size] = 0;
    fw_printf("[%T] boot-args %s\n", out);
}

void udc_dfu_run(uint64_t load,
                 uint64_t end)
{
    if(end <= load + 0x2000)
    {
        fw_printf("[%T] UDC DFU: insufficient memory window\n");
        return;
    }

    ep0_dma_buf = (uint8_t *)(uintptr_t)load;
    dfu.buf = (uint8_t *)(uintptr_t)(load + 0x1000);
    dfu.capacity = end - (load + 0x1000);
    dfu.usb_config = 0;
    dfu_reset_state();

    udc_init();
    udc_write(UDC_REG_CTRL, UDC_CTRL_RUN);

    /* hello imobiledevice utils, it is me! */
    fw_printf("[%T] waiting for USB DFU host (VID=0x05AC PID=0x1227 ECID=0x%llx)\n", (unsigned long long)img4_this_device.ecid);

    for(;;)
    {
        uint64_t irq = udc_read(UDC_REG_IRQ_STAT);

        if(irq & UDC_IRQ_BUS_RESET)
        {
            udc_write(UDC_REG_IRQ_STAT, UDC_IRQ_BUS_RESET);
            dfu_reset_state();
            continue;
        }

        if(irq & UDC_IRQ_SETUP_PKT)
        {
            uint64_t setup = udc_read(UDC_REG_SETUP);
            udc_write(UDC_REG_IRQ_STAT, UDC_IRQ_SETUP_PKT);
            handle_setup_packet(setup);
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

            fw_printf("[%T] DFU download complete (%llu bytes, img4=%zu bytes)\n", (unsigned long long)dfu.offset, img4_len);
            struct img4_root root = {
                .public_key = img4_root_public_key,
                .subject = img4_root_subject,
                .subject_size = sizeof(img4_root_subject),
            };
            struct img4_image ebss_image;
            int err = img4_verify(dfu.buf, img4_len, "ebss", &root, &img4_this_device, &ebss_image);
            if(err != IMG4_OK)
            {
                fw_printf("[%T] DFU eBSS signature invalid: %s\n", img4_error(err));
                dfu.status = DFU_STATUS_ERR_VERIFY;
                dfu.state = DFU_STATE_ERROR;
                dfu.offset = 0;
                continue;
            }

            fw_printf("[%T] eBSS verified! Detaching DFU and jumping to %p\n", ebss_image.data);
            udc_detach();

            struct e64_boot_info boot_info;
            fw_memset(&boot_info, 0, sizeof(boot_info));
            boot_info.magic = E64BOOT_INFO_MAGIC;
            boot_info.version = E64BOOT_INFO_VERSION;
            boot_info.memory_size = mmio_read64(EMEX64_MC_REG_SIZE);
            boot_info.cores = (mmio_read64(EMEX64_APIC_REG_VERSION) >> 8) & 0xFF;
            boot_info.firmware_end = (u64)__bss_end;
            boot_info.image_start = load;
            boot_info.image_end = load + img4_len;
            read_boot_args(boot_info.cmdline, sizeof(boot_info.cmdline));
            fw_printf("[%T] jumping to 0x%lx\n", (uint64_t)(uintptr_t)ebss_image.data);
            
            fw_jump((uint64_t)(uintptr_t)ebss_image.data, &boot_info);
        }
    }
}
