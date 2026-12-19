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

#ifndef __ARCH_EMEX64_MMIO_H
#define __ARCH_EMEX64_MMIO_H

#include <stdint.h>
#include <stdlib.h>
#include <arch/emex64/cr.h>

/* base information */
#define EMEX64_PAGE_SIZE                    0x2000UL
#define EMEX64_PAGE_MASK                    (EMEX64_PAGE_SIZE - 1)
#define EMEX64_PAGE_ROUND_DOWN(x)           ((x) & ~((EMEX64_PAGE_SIZE) - 1))
#define EMEX64_PAGE_ROUND_UP(x)             (((x) + (EMEX64_PAGE_SIZE) - 1) & ~((EMEX64_PAGE_SIZE) - 1))
#define EMEX64_IS_ALIGNED_64(addr)          (((addr) & 0x7) == 0)

/* exists before DRAM */
#define EMEX64_SRAM_BASE                    0x00040000UL
#define EMEX64_SRAM_END                     0x003FFFFFUL
#define EMEX64_SRAM_SIZE                    (EMEX64_SRAM_END - EMEX64_SRAM_BASE)

/* and DRAM */
#define EMEX64_DRAM_BASE                    0x00400000UL
/*
 * the end is how much tf you installed
 * into ur fucking OpenBoard.
 */

/* the main bases */
#define EMEX64_MMIO_BASE                    0x0020000000000000

/* interrupt controller */
#define EMEX64_IC_BASE                      (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 0))
#define EMEX64_IC_REG_PENDING               EMEX64_IC_BASE
#define EMEX64_IC_REG_ENABLED               (EMEX64_IC_BASE + 0x08)
#define EMEX64_IC_REG_CTRL                  (EMEX64_IC_BASE + 0x10)
#define EMEX64_IC_REG_VECTOR                (EMEX64_IC_BASE + 0x18)
#define EMEX64_IC_REG_ACK                   (EMEX64_IC_BASE + 0x20)
#define EMEX64_IC_REG_CURRENT               (EMEX64_IC_BASE + 0x28)

#define EMEX64_IC_CTRL_ENABLE               0x1

#define EMEX64_IC_IRQ_EXCEPTION             0
#define EMEX64_IC_IRQ_TIMER                 1
#define EMEX64_IC_IRQ_DISK                  2
#define EMEX64_IC_IRQ_NETWORK               3
#define EMEX64_IC_IRQ_SOFTWARE              4
#define EMEX64_IC_IRQ_UART                  5
#define EMEX64_IC_IRQ_8042                  6
#define EMEX64_IC_IRQ_MAX                   64

/* advanced programmable interrupt controller */
#define EMEX64_APIC_BASE                    (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 1))
#define EMEX64_APIC_REG_ID                  EMEX64_APIC_BASE
#define EMEX64_APIC_REG_VERSION             (EMEX64_APIC_BASE + 0x08)
#define EMEX64_APIC_REG_IPI_STATUS          (EMEX64_APIC_BASE + 0x10)
#define EMEX64_APIC_REG_ICR                 (EMEX64_APIC_BASE + 0x18)
#define EMEX64_APIC_REG_START               (EMEX64_APIC_BASE + 0x20)
#define EMEX64_APIC_REG_ARG                 (EMEX64_APIC_BASE + 0x28)
#define EMEX64_APIC_REG_RUNNING             (EMEX64_APIC_BASE + 0x30)
#define EMEX64_APIC_REG_TIMER               (EMEX64_APIC_BASE + 0x40)

/* timer */
#define EMEX64_TIMER_BASE                   (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 2))
#define EMEX64_TIMER_REG_CTRL               EMEX64_TIMER_BASE
#define EMEX64_TIMER_REG_COUNT              (EMEX64_TIMER_BASE + 0x08)
#define EMEX64_TIMER_REG_COMPARE            (EMEX64_TIMER_BASE + 0x10)
#define EMEX64_TIMER_REG_STATUS             (EMEX64_TIMER_BASE + 0x18)
#define EMEX64_TIMER_REG_FREQ               (EMEX64_TIMER_BASE + 0x20)

#define EMEX64_TIMER_CTRL_ENABLE            (1 << 0)
#define EMEX64_TIMER_CTRL_IRQ_EN            (1 << 1)
#define EMEX64_TIMER_CTRL_PERIODIC          (1 << 2)

#define EMEX64_TIMER_STATUS_IRQ             (1 << 0)

/* real time clock */
#define EMEX64_RTC_BASE                     (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 3))
#define EMEX64_RTC_REG_SECONDS              EMEX64_RTC_BASE
#define EMEX64_RTC_REG_MINUTES              (EMEX64_RTC_BASE + 0x08)
#define EMEX64_RTC_REG_HOURS                (EMEX64_RTC_BASE + 0x10)
#define EMEX64_RTC_REG_DAY                  (EMEX64_RTC_BASE + 0x18)
#define EMEX64_RTC_REG_MONTH                (EMEX64_RTC_BASE + 0x20)
#define EMEX64_RTC_REG_YEAR                 (EMEX64_RTC_BASE + 0x28)
#define EMEX64_RTC_REG_WEEKDAY              (EMEX64_RTC_BASE + 0x30)

/* universal asynchronousy receiver transmitter */
#define EMEX64_UART_BASE                    (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 4))
#define EMEX64_UART_REG_DATA                EMEX64_UART_BASE
#define EMEX64_UART_REG_STATUS              (EMEX64_UART_BASE + 0x08)
#define EMEX64_UART_REG_CONTROL             (EMEX64_UART_BASE + 0x10)

#define EMEX64_UART_STATUS_RX_READY         (1 << 0)
#define EMEX64_UART_STATUS_TX_EMPTY         (1 << 1)
#define EMEX64_UART_STATUS_RX_FULL          (1 << 2)
#define EMEX64_UART_STATUS_OVERFLOW         (1 << 3)

#define EMEX64_UART_CTRL_RX_IRQ_EN          (1 << 0)
#define EMEX64_UART_CTRL_TX_IRQ_EN          (1 << 1)
#define EMEX64_UART_CTRL_RESET              (1 << 2)

/* memory controller */
#define EMEX64_MC_BASE                      (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 5))
#define EMEX64_MC_REG_SIZE                  EMEX64_MC_BASE
#define EMEX64_MC_REG_KTRR_SIZE             (EMEX64_MC_BASE + 0x08)
#define EMEX64_MC_REG_KTRR_LOCKED           (EMEX64_MC_BASE + 0x10)
#define EMEX64_MC_REG_KTRR_BASE             (EMEX64_MC_BASE + 0x18)
#define EMEX64_MC_REG_DRAM_BASE             (EMEX64_MC_BASE + 0x20)
#define EMEX64_MC_REG_DRAM_CTRL             (EMEX64_MC_BASE + 0x28)
#define EMEX64_MC_REG_DRAM_STATUS           (EMEX64_MC_BASE + 0x30)
#define EMEX64_MC_REG_DRAM_TIMING           (EMEX64_MC_BASE + 0x38)
#define EMEX64_MC_REG_DRAM_PATTERN          (EMEX64_MC_BASE + 0x40)
#define EMEX64_MC_REG_DRAM_EYE              (EMEX64_MC_BASE + 0x48)
#define EMEX64_MC_REG_DRAM_LOCK             (EMEX64_MC_BASE + 0x50)

#define EMEX64_MC_CTRL_PWR_EN               (1ULL << 0)
#define EMEX64_MC_CTRL_PLL_EN               (1ULL << 1)
#define EMEX64_MC_CTRL_ZQ_CAL               (1ULL << 2)
#define EMEX64_MC_CTRL_EYE_TRAIN            (1ULL << 3)
#define EMEX64_MC_CTRL_DRAM_EN              (1ULL << 4)

#define EMEX64_MC_STAT_PWR_OK               (1ULL << 0)
#define EMEX64_MC_STAT_PLL_LOCKED           (1ULL << 1)
#define EMEX64_MC_STAT_ZQ_DONE              (1ULL << 2)
#define EMEX64_MC_STAT_TRAIN_DONE           (1ULL << 3)
#define EMEX64_MC_STAT_READY                (1ULL << 4)
#define EMEX64_MC_ERR_MASK                  (0xFFULL << 8)

#define EMEX64_MC_TIMING_PACK(tcl, trcd, trp, tras) ((uint64_t)(tcl) | ((uint64_t)(trcd) << 8) | ((uint64_t)(trp) << 16) | ((uint64_t)(tras) << 24))

/* platform */
#define EMEX64_PLATFORM_BASE                (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 6))
#define EMEX64_PLATFORM_REG_PWR             EMEX64_PLATFORM_BASE

/* PS/2 controller */
#define EMEX64_8042_BASE                    (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 7))
#define EMEX64_8042_REG_DATA                EMEX64_8042_BASE
#define EMEX64_8042_REG_STATUS              (EMEX64_8042_BASE + 0x08)

/* peripheral component interconnect express root complex */
#define EMEX64_PCIE_BASE                    (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 8))
#define EMEX64_PCIE_RC_REG_ID               EMEX64_PCIE_BASE
#define EMEX64_PCIE_RC_REG_ECAM_BASE        (EMEX64_PCIE_BASE + 0x08)
#define EMEX64_PCIE_RC_REG_ECAM_BUSES       (EMEX64_PCIE_BASE + 0x10)
#define EMEX64_PCIE_RC_REG_MMIO_BASE        (EMEX64_PCIE_BASE + 0x18)
#define EMEX64_PCIE_RC_REG_MMIO_SIZE        (EMEX64_PCIE_BASE + 0x20)
#define EMEX64_PCIE_RC_REG_IRQ_BASE         (EMEX64_PCIE_BASE + 0x28)
#define EMEX64_PCIE_RC_REG_IRQ_COUNT        (EMEX64_PCIE_BASE + 0x30)
#define EMEX64_PCIE_RC_REG_PCI_ECAM_BASE    (EMEX64_PCIE_BASE + 0x38)

#define EMEX64_PCIE_ECAM_BASE               (EMEX64_MMIO_BASE + 0x0000000100000000)
#define EMEX64_PCIE_ECAM_SIZE               0x0000000020000000
#define EMEX64_PCIE_MMIO_BASE               (EMEX64_MMIO_BASE + 0x0000000200000000)
#define EMEX64_PCIE_MMIO_SIZE               0x0000000100000000
#define EMEX64_MMIO_END                     (EMEX64_PCIE_MMIO_BASE + EMEX64_PCIE_MMIO_SIZE)

/* input output advanced programmable interrupt controller */
#define EMEX64_IOAPIC_BASE                  (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 9))
#define EMEX64_IOAPIC_REG_VERSION           EMEX64_IOAPIC_BASE
#define EMEX64_IOAPIC_REG_ROUTE             (EMEX64_IOAPIC_BASE + 0x100)

/* central processing unit identification */
#define EMEX64_CPUID_BASE                   (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 10))
#define EMEX64_CPUID_REG_VENDOR             EMEX64_CPUID_BASE
#define EMEX64_CPUID_REG_MODEL              (EMEX64_CPUID_BASE + 0x08)
#define EMEX64_CPUID_REG_ISA                (EMEX64_CPUID_BASE + 0x10)
#define EMEX64_CPUID_REG_FEATURES           (EMEX64_CPUID_BASE + 0x18)
#define EMEX64_CPUID_REG_ECID               (EMEX64_CPUID_BASE + 0x20)  /* use syscfg nowadays */
#define EMEX64_CPUID_REG_BRAND              (EMEX64_CPUID_BASE + 0x40)

/* non volatile random access memory */
#define EMEX64_NVRAM_BASE                   (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 11))
#define EMEX64_NVRAM_REG_NONCE_CTRL         (EMEX64_NVRAM_BASE + 0x10008)
#define EMEX64_NVRAM_REG_AP_NONCE           (EMEX64_NVRAM_BASE + 0x10010)
#define EMEX64_NVRAM_REG_BOOT_NONCE         (EMEX64_NVRAM_BASE + 0x10030)
#define EMEX64_NVRAM_REG_AP_NONCE_GENERATOR (EMEX64_NVRAM_BASE + 0x10050)

#define EMEX64_NVRAM_BYTES                  0x10000UL

#define EMEX64_NVRAM_NONCE_BYTES            32
#define EMEX64_NVRAM_NONCE_GENERATE         1
#define EMEX64_NVRAM_NONCE_COMMIT           2

/* USB device controller */
#define EMEX64_UDC_BASE                     (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 32))
#define EMEX64_UDC_REG_CTRL                 EMEX64_UDC_BASE
#define EMEX64_UDC_REG_STATUS               (EMEX64_UDC_BASE + 0x08)
#define EMEX64_UDC_REG_IRQ_STAT             (EMEX64_UDC_BASE + 0x10)
#define EMEX64_UDC_REG_IRQ_MASK             (EMEX64_UDC_BASE + 0x18)
#define EMEX64_UDC_REG_DEV_ADDR             (EMEX64_UDC_BASE + 0x20)
#define EMEX64_UDC_REG_SETUP                (EMEX64_UDC_BASE + 0x28)
#define EMEX64_UDC_REG_EP0_CTRL             (EMEX64_UDC_BASE + 0x30)
#define EMEX64_UDC_REG_EP0_DMA              (EMEX64_UDC_BASE + 0x38)
#define EMEX64_UDC_REG_EP0_LEN              (EMEX64_UDC_BASE + 0x40)
#define EMEX64_UDC_REG_EP0_STAT             (EMEX64_UDC_BASE + 0x48)

/* system configuration */
#define EMEX64_SYSCFG_BASE                  (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 33))
#define EMEX64_SYSCFG_RCFG_BASE             EMEX64_SYSCFG_BASE
#define EMEX64_SYSCFG_WCFG_BASE             (EMEX64_SYSCFG_BASE + EMEX64_PAGE_SIZE)
#define EMEX64_SYSCFG_RCFG_REG_MVER         EMEX64_SYSCFG_RCFG_BASE
#define EMEX64_SYSCFG_RCFG_REG_ECID         (EMEX64_SYSCFG_RCFG_BASE + 0x08)
#define EMEX64_SYSCFG_RCFG_REG_CPID         (EMEX64_SYSCFG_RCFG_BASE + 0x10)
#define EMEX64_SYSCFG_RCFG_REG_BDID         (EMEX64_SYSCFG_RCFG_BASE + 0x18)
#define EMEX64_SYSCFG_RCFG_REG_CPRO         (EMEX64_SYSCFG_RCFG_BASE + 0x20)
#define EMEX64_SYSCFG_RCFG_REG_CSEC         (EMEX64_SYSCFG_RCFG_BASE + 0x28)
#define EMEX64_SYSCFG_RCFG_REG_CEPO         (EMEX64_SYSCFG_RCFG_BASE + 0x30)
#define EMEX64_SYSCFG_RCFG_REG_SDOM         (EMEX64_SYSCFG_RCFG_BASE + 0x38)
#define EMEX64_SYSCFG_RCFG_REG_CPRV         (EMEX64_SYSCFG_RCFG_BASE + 0x40)
#define EMEX64_SYSCFG_WCFG_REG_LOCK         EMEX64_SYSCFG_WCFG_BASE
#define EMEX64_SYSCFG_WCFG_REG_SRNM         (EMEX64_SYSCFG_WCFG_BASE + 0x08)
#define EMEX64_SYSCFG_WCFG_REG_OBSN         (EMEX64_SYSCFG_WCFG_BASE + 0x18)
#define EMEX64_SYSCFG_WCFG_REG_MODL         (EMEX64_SYSCFG_WCFG_BASE + 0x38)
#define EMEX64_SYSCFG_WCFG_REG_REGN         (EMEX64_SYSCFG_WCFG_BASE + 0x48)
#define EMEX64_SYSCFG_WCFG_REG_BREV         (EMEX64_SYSCFG_WCFG_BASE + 0x50)
#define EMEX64_SYSCFG_WCFG_REG_WMAC         (EMEX64_SYSCFG_WCFG_BASE + 0x58)
#define EMEX64_SYSCFG_WCFG_REG_BMAC         (EMEX64_SYSCFG_WCFG_BASE + 0x60)
#define EMEX64_SYSCFG_WCFG_REG_EMAC         (EMEX64_SYSCFG_WCFG_BASE + 0x68)
#define EMEX64_SYSCFG_WCFG_REG_DCLR         (EMEX64_SYSCFG_WCFG_BASE + 0x70)
#define EMEX64_SYSCFG_WCFG_REG_CSRL         (EMEX64_SYSCFG_WCFG_BASE + 0x78)

/* low level bootloader flash */
#define EMEX64_LLBF_BASE                    (EMEX64_MMIO_BASE + (EMEX64_PAGE_SIZE * 35))
#define EMEX64_LLBF_REG_CTRL                EMEX64_LLBF_BASE
#define EMEX64_LLBF_REG_STATUS              (EMEX64_LLBF_BASE + 0x08)
#define EMEX64_LLBF_REG_CAPACITY            (EMEX64_LLBF_BASE + 0x10)
#define EMEX64_LLBF_REG_OFFSET              (EMEX64_LLBF_BASE + 0x18)
#define EMEX64_LLBF_REG_DATA                (EMEX64_LLBF_BASE + 0x20)
#define EMEX64_LLBF_REG_ERASE_SIZE          (EMEX64_LLBF_BASE + 0x28)
#define EMEX64_LLBF_REG_DMA_ADDR            (EMEX64_LLBF_BASE + 0x30)
#define EMEX64_LLBF_REG_ERROR               (EMEX64_LLBF_BASE + 0x38)

/* helper symbols */
static inline uint64_t mmio_read64(uint64_t addr)
{
    uint64_t main_pt_entry = cr_read(EMEX64_CR_CRPTB);
    cr_write(EMEX64_CR_CRPTB, 0x0);
    uint64_t value = *(volatile uint64_t *)addr;
    cr_write(EMEX64_CR_CRPTB, main_pt_entry);
    return value;
}

static inline void mmio_write64(uint64_t addr,
                                uint64_t value)
{
    uint64_t main_pt_entry = cr_read(EMEX64_CR_CRPTB);
    cr_write(EMEX64_CR_CRPTB, 0x0);
    *(volatile uint64_t *)addr = value;
    cr_write(EMEX64_CR_CRPTB, main_pt_entry);
}

#endif /* __ARCH_EMEX64_MMIO_H */
