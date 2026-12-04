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

#ifndef EBOOT_FW_H
#define EBOOT_FW_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdarg.h>
#include <export.h>

#define BOOTROM_VERSION_MAJOR   1
#define BOOTROM_VERSION_MINOR   5
#define BOOTROM_VERSION_PATCH   0

#define EMEX64_PAGE_SIZE        0x2000UL
#define EMEX64_MMIO_BASE        0x0020000000000000UL

#define EMEX64_MC_REG_SIZE      (EMEX64_MMIO_BASE + EMEX64_PAGE_SIZE * 5)
#define EMEX64_APIC_REG_VERSION (EMEX64_MMIO_BASE + EMEX64_PAGE_SIZE * 1 + 0x08)

#define EMEX64_IC_BASE          (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 0))     /* Interrupt Controller */
#define EMEX64_APIC_BASE        (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 1))     /* Advanced Programmable Interrupt Controller */
#define EMEX64_TIMER_BASE       (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 2))
#define EMEX64_RTC_BASE         (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 3))
#define EMEX64_UART_BASE        (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 4))
#define EMEX64_MC_BASE          (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 5))
#define EMEX64_PLATFORM_BASE    (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 6))
#define EMEX64_8042_BASE        (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 7))
#define EMEX64_PCIE_BASE        (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 8))     /* PCIe Root Complex */
#define EMEX64_IOAPIC_BASE      (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 9))     /* Input Output Advanced Programmable Interrupt Controller */
#define EMEX64_CPUID_BASE       (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 10))    /* CPU Identification */

/* PCIe related crap*/
#define EMEX64_PCIE_ECAM_BASE   (EMEX64_MMIO_BASE + 0x0000000100000000)
#define EMEX64_PCIE_ECAM_SIZE   0x0000000020000000
#define EMEX64_PCIE_MMIO_BASE   (EMEX64_MMIO_BASE + 0x0000000200000000)
#define EMEX64_PCIE_MMIO_SIZE   0x0000000100000000

extern uint64_t gui_fb;
extern uint16_t gui_width, gui_height;
extern uint64_t display_bar;

static inline uint64_t fw_ram_end(void)
{
    return gui_fb ? gui_fb : *(volatile uint64_t *)EMEX64_MC_REG_SIZE;
}

#define EMEX64_TIMER            (EMEX64_MMIO_BASE + EMEX64_PAGE_SIZE * 2)
#define TIMER_CTRL              0x00
#define TIMER_COUNT             0x08
#define TIMER_COMPARE           0x10
#define TIMER_STATUS            0x18
#define TIMER_FREQ              0x20
#define TIMER_CTRL_ENABLE       (1UL << 0)
#define TIMER_CTRL_IRQ          (1UL << 1)
#define TIMER_CTRL_PERIODIC     (1UL << 2)

#define EMEX64_PLATFORM_REG_PWR (EMEX64_PLATFORM_BASE + 0x00)

#define EMEX64_MC_REG_KTRR_SIZE   (EMEX64_MC_REG_SIZE + 0x08)
#define EMEX64_MC_REG_KTRR_LOCKED (EMEX64_MC_REG_SIZE + 0x10)
#define EMEX64_MC_REG_KTRR_BASE   (EMEX64_MC_REG_SIZE + 0x18)

/* CPUID ECID shit */
#define EMEX64_CPUID_REG_ECID   (EMEX64_CPUID_BASE + 0x20)

/* MMIO registers are aligned to a quad word boundary */
static inline uint64_t mmio_read64(uint64_t addr)
{
    return *(volatile uint64_t *)addr;
}

static inline void mmio_write64(uint64_t addr,
                                uint64_t value)
{
    *(volatile uint64_t *)addr = value;
}

#define FW_CR_CREL      0
#define FW_CR_CRKSP     1
#define FW_CR_CREXC     2
#define FW_CR_CRISA     6

#define fw_cr_read(cr)                                                          \
({                                                                              \
    uint64_t __v;                                                               \
    __asm__ __volatile__("cmovb %0, %1" : "=r"(__v) : "i"(cr));                 \
    __v;                                                                        \
})

#define fw_cr_write(cr, val)                                                    \
do                                                                              \
{                                                                               \
    uint64_t __v = (uint64_t)(val);                                             \
    __asm__ __volatile__("cmov %0, %1" : : "i"(cr), "r"(__v) : "memory");       \
} while(0)

static inline void fw_hlt(void)
{
    __asm__ __volatile__("hlt" ::: "memory");
}

static inline void fw_brk(void)
{
    __asm__ __volatile__("brk 0" ::: "memory");
}

/* string.c */
EBOOT_EXPORT void *memset(void *dst, int value, size_t len);
EBOOT_EXPORT void *memcpy(void *dst, const void *src, size_t len);
EBOOT_EXPORT void *memmove(void *dst, const void *src, size_t len);
EBOOT_EXPORT int memcmp(const void *a, const void *b, uint64_t len);
EBOOT_EXPORT int strncmp(const char *s1, const char *s2, size_t n);

/* put.c */
EBOOT_EXPORT void putc(int c);
EBOOT_EXPORT void puts(const char *s);

/* fwlib.c */
EBOOT_EXPORT void fw_printf(const char *fmt, ...);
EBOOT_EXPORT void fw_vprintf(const char *fmt, va_list ap);
EBOOT_EXPORT uint32_t fw_crc32_update(uint32_t crc, const void *data, uint64_t len);
EBOOT_EXPORT void fw_put_size(uint64_t bytes);
EBOOT_EXPORT void fw_jump(uint64_t entry, void *arg) __attribute__((noreturn));

/* exc.c */
EBOOT_EXPORT void fw_hang(void) __attribute__((noreturn));
EBOOT_EXPORT void panic(const char *why) __attribute__((noreturn));

/* the linker script exposes those */
extern char __data_start[] __attribute__((visibility("hidden")));
extern char __bss_start[] __attribute__((visibility("hidden")));
extern char __bss_end[] __attribute__((visibility("hidden")));

#endif /* EBOOT_FW_H */
