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

#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <fw.h>
#include <EmexToolchain/Boot/e64boot.h>
#include <boot/header.h>
#include <config.h>
#include <loader/root.h>
#include <loader/loader.h>
#include <loader/image.h>
#include <libimg4pq/img4.h>
#include <loader/elfreloc.h>
#include <libimg4pq/crypto/shake256.h>
#include <io/udc.h>
#include <io/disk.h>
#include <io/uart.h>
#include <io/pcie.h>
#include <io/blk.h>
#include <io/nvme.h>
#include <io/sata.h>
#include <io/usb.h>
#include <io/llbf.h>
#include <io/8042.h>
#include <fs/fat.h>
#include <interrupt.h>
#include <display.h>
#include <nvram.h>
#include <string.h>
#include <stdio.h>
#include <gui.h>
#include <banner.h>
#include <syscfg.h>
#include <dram.h>
#include <kcboot.h>
#include <recovery.h>
#include <ota.h>

/* entry points */
const char *tlabel_table[kEBootStageCount] = {
    [kEBootStageLLB] = "LLB",
    [kEBootStageEBoot] = "eBoot",
    [kEBootStageEBSS] = "eBSS",
    [kEBootStageEBEC] = "eBEC",
};

/* default sinks */
struct put_sink uart_sink = {
    .fn = uart_putc,
    .always = true,
};

static bool img4_bootstrap(struct eboot_info *eboot_info)
{
    /* finding syscfg read-only data for crypto verification */
    img4_this_device.chip = syscfg_get_cpid();
    img4_this_device.ecid = syscfg_get_ecid();
    img4_this_device.board = syscfg_get_bdid();
    img4_this_device.epoch = syscfg_get_cepo();
    if(img4_this_device.ecid == 0)
    {
        printf("[%T] ECID is null which is illegal\n");
        return false;
    }

    if(eboot_info != NULL)
    {
        memcpy(img4_this_device.nonce_hash, eboot_info->img4_nonce_hash, IMG4_NONCE_HASH_SIZE);
        memcpy(img4_this_device.im4m_digest, eboot_info->im4m_digest, IMG4_DIGEST_SIZE);
    }
    else
    {
        /* initializing installed boot personalization */
        uint8_t nonce[NVRAM_NONCE_BYTES];
        uint8_t hash[IMG4_NONCE_HASH_SIZE];
        nvram_read_boot_nonce(nonce);
        shake256(hash, sizeof(hash), nonce, sizeof(nonce));
        memcpy(img4_this_device.nonce_hash, hash, sizeof(hash));
    }

    return true;
}

static void eboot_switch_nonce_bootnonce(void)
{
    /* initializing installed boot personalization */
    uint8_t nonce[NVRAM_NONCE_BYTES];
    uint8_t hash[IMG4_NONCE_HASH_SIZE];
    nvram_read_boot_nonce(nonce);
    shake256(hash, sizeof(hash), nonce, sizeof(nonce));
    memcpy(img4_this_device.nonce_hash, hash, sizeof(hash));
}

static void eboot_switch_nonce_apnonce(void)
{
    /* initializing ApNonce generator if needed */
    uint8_t nonce[NVRAM_NONCE_BYTES];
    uint8_t hash[IMG4_NONCE_HASH_SIZE];
    uint64_t nonce_generator = mmio_read64(NVRAM_BASE + NVRAM_REG_AP_NONCE_GENERATOR);
    if(nonce_generator == 0)
    {
        printf("[%T] ApNonce generator is 0, trying to generate\n");

        /* trying to generate new random number for nonce generator */
        for(uint32_t attempt = 0; attempt < 16 && nonce_generator == 0; attempt++)
        {
            /* on real hardware it could be the case it is not yet ready */
            __asm__ __volatile__("rdrnd %0" : "=r"(nonce_generator));
            if(nonce_generator != 0)
            {
                break;
            }

            /*
             * TODO: add a sleep symbol to libc (must be timer based
             * we don't wanna burn CPU cycles), 2nd of all, we wanna
             * give TRNG time to setup, and 3rd of all we don't wanna
             * generate heat in a SecureROM, like at all.
             *
             * usleep(500);
             */
        }

        /* assigning new nonce generator */
        mmio_write64(NVRAM_BASE + NVRAM_REG_AP_NONCE_GENERATOR, nonce_generator);

        /* checking if nonce generator value write was successful */
        nonce_generator = mmio_read64(NVRAM_BASE + NVRAM_REG_AP_NONCE_GENERATOR);
        if(nonce_generator == 0)
        {
            printf("[%T] ApNonce generator is still 0 which is illegal\n");
            return;
        }
    }

    /* initializing DFU personalization =3 */
    if(nvram_generate_nonce())
    {
        printf("[%T] ApNonce generation failed\n");
        return;
    }
    nvram_read_nonce(nonce);
    shake256(hash, sizeof(hash), nonce, sizeof(nonce));
    memcpy(img4_this_device.nonce_hash, hash, sizeof(hash));
}

#if !__SecureROM__

static void __eboot_malloc_init(struct e64_boot_info *info)
{
    uint64_t heap_start = ((uint64_t)(uintptr_t)__eboot_end + EMEX64_PAGE_SIZE - 1) & ~(uint64_t)(EMEX64_PAGE_SIZE - 1);
    uint64_t ram_end = fw_ram_end();

    if(info->fb_base != 0 && info->fb_base > heap_start && info->fb_base < ram_end)
    {
        ram_end = info->fb_base;
    }

    if(ram_end <= heap_start)
    {
        printf("[%T] invalid memory layout\n");
        return;
    }

    malloc_init((uintptr_t)heap_start, (size_t)(ram_end - heap_start));
}

static void eboot_recovery_mode_run(struct e64_boot_info *info,
                                    struct eboot_info *eboot_info,
                                    elf_symtab_t *symtab)
{
    /* reserve half of free DRAM for USB uploads so ramdisk + kernel fit alongside it */
    size_t upload_capacity = (malloc_max_aligned(EMEX64_PAGE_SIZE) / 2) & ~(size_t)(EMEX64_PAGE_SIZE - 1);
    void *upload_buf = memalign(EMEX64_PAGE_SIZE, upload_capacity);
    if(upload_buf == NULL)
    {
        printf("[%T] out of memory for recovery upload buffer\n");
        return;
    }

    struct recovery_context ctx = {
        .info = info,
        .einfo = eboot_info,
        .symtab = symtab,
        .upload_buf = upload_buf,
    };

    verbosef("[%T] upload buffer: %p (capacity=%llu)\n", upload_buf, (unsigned long long)upload_capacity);

    /* zero out cmdline before doing anything */
    memset(info->cmdline, 0, sizeof(info->cmdline));

    udc_recovery_run((uintptr_t)upload_buf, upload_capacity, recovery_command, &ctx);
}

struct put_sink gui_sink = {
    .fn = gui_putc,
    .always = false,
};

void eboot_main(struct e64_boot_info *info, struct eboot_info *eboot_info) __asm__("eboot_main");
void eboot_main(struct e64_boot_info *info,
                struct eboot_info *eboot_info)
{
    interrupt_init();
    interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, exception_handler);
    put_register(uart_sink);
    put_tlabel_set("prestage");

    if(info == NULL || info->magic != E64BOOT_INFO_MAGIC)
    {
        printf("[%T] earlier stage gave no valid boot info\n");
        return;
    }

    if(eboot_info == NULL || eboot_info->magic != EBOOT_INFO_MAGIC || eboot_info->version < 3)
    {
        printf("[%T] earlier stage gave no valid eboot info\n");
        return;
    }

    /* setting verbose mode */
    verbose_set(eboot_info->verbose);

    /* header compat */
    if(eboot_info->version < 4)
    {
        /*
         * pretty determinstic, if we branch into
         * this we are LLB/eBSS, getting jump_fw'd
         * from a old SecureROM.
         *
         * Quiz question... how do we know which flavour
         * we are supposed to run as?
         *
         * It is easy.. the boot port.. and partition.
         * They are zero when it is eBSS.
         */
        static struct eboot_info eboot_info_new;
        memcpy(&eboot_info_new, eboot_info, offsetof(struct eboot_info, stage));

        /* now the check */
        if(info->boot_device == 0 &&
           info->boot_port == 0 &&
           info->partition_lba == 0)
        {
            /* eBSS */
            eboot_info_new.stage = kEBootStageEBSS;
        }
        else
        {
            eboot_info_new.stage = kEBootStageLLB;
        }

        /*
         * don't forget updating, otherwise the next stage
         * thinks, it is LLB or eBSS.
         */
        eboot_info_new.version = EBOOT_INFO_VERSION;

        /* and now we simply reassign the header ptr */
        eboot_info = &eboot_info_new;
    }

    /* mode compatibility */
    if(eboot_info->version < 5)
    {
        static struct eboot_info eboot_info_new;
        memcpy(&eboot_info_new, eboot_info, offsetof(struct eboot_info, mode));
        eboot_info_new.mode = kEBootModeNormal;
        eboot_info = &eboot_info_new;
    }

    put_tlabel_set(tlabel_table[eboot_info->stage]);

    /* finding syscfg read-only data for crypto verification */
    if(!img4_bootstrap(eboot_info))
    {
        return;
    }

    if(eboot_info->stage == kEBootStageLLB ||
       eboot_info->stage == kEBootStageEBSS)
    {
        uint64_t dram_base = 0;
        uint64_t dram_size = 0;
        uint64_t dram_eye = 0;
        int dram_rc = dram_init(&dram_base, &dram_size, &dram_eye);
        if(dram_rc != 0)
        {
            printf("[%T] DRAM training failed (%d, status=0x%llx)\n", dram_rc, (unsigned long long)mmio_read64(EMEX64_MC_REG_DRAM_STATUS));
            return;
        }

        /* trying to initialize PCIe */
        if(pcie_init() <= 0)
        {
            return;
        }

        /* hello framebuffer basically */
        bool gui_is_up = gui_init();
        if(gui_is_up)
        {
            put_register(gui_sink);
        }

        banner_output(eboot_info->stage);
        verbosef("[%T] DRAM trained (base=0x%llx size=%llu MiB eye=0x%llx)\n", (unsigned long long)dram_base, (unsigned long long)(dram_size >> 20), (unsigned long long)dram_eye);

        __eboot_malloc_init(info);

        /* for the eBoot load stage */
        struct img4_image eboot_image;
        const char *jmp_component_name = NULL;

        if(eboot_info->stage == kEBootStageLLB)
        {
            if(eboot_info->mode != kEBootModeRecovery)
            {
                /* lock down configuration and LLB flash */
                syscfg_lock();
                llbf_lock();
            }

            jmp_component_name = "eBoot";

            static struct disk boot_disk;
            static struct universal_fs_volume boot_volume;
            bool loaded = false;

            if(info->boot_device != 0)
            {
                if(!loader_open_disk(info->boot_device, info->boot_port, &boot_disk))
                {
                    return;
                }

                if(!loader_open_volume(&boot_disk, info->partition_lba, &boot_volume))
                {
                    return;
                }

                verbosef("[%T] loading eBoot img4 payload\n");
                if(loader_load_img4(&boot_volume, EBOOT_LOADER_IMAGE_EBOOT_PATH, EBOOT_LOADER_IMAGE_EBOOT_TYPE, &eboot_image, true) != IMG4_OK)
                {
                    return;
                }

                loaded = true;
            }
            else
            {
                /*
                 * booted from LLBF, since SecureROM doesn't
                 * initialize IO drivers in that case,
                 * we need to do that and also find the boot
                 * disk.
                 */
                nvme_init();
                sata_init();
                usb_init();

                int blkc = blk_count();
                for(int i = 0; i < blkc && !loaded; i++)
                {
                    struct blkdev *d = blk_get(i);
                    if(d == NULL)
                    {
                        continue;
                    }

                    if(!loader_open_disk(d->target.device, d->target.port, &boot_disk))
                    {
                        continue;
                    }

                    for(uint32_t j = 0; j < BLK_MAX_PARTITIONS && d->target.partitions[j].sectors > 0; j++)
                    {
                        if(!loader_open_volume(&boot_disk, d->target.partitions[j].lba, &boot_volume))
                        {
                            continue;
                        }

                        verbosef("[%T] loading eBoot img4 payload\n");

                        if(loader_load_img4(&boot_volume, EBOOT_LOADER_IMAGE_EBOOT_PATH, EBOOT_LOADER_IMAGE_EBOOT_TYPE, &eboot_image, true) == IMG4_OK)
                        {
                            info->boot_device = d->target.device;
                            info->boot_port = d->target.port;
                            info->partition_lba = d->target.partitions[j].lba;
                            info->partition_sectors = d->target.partitions[j].sectors;
                            loaded = true;
                            break;
                        }
                    }
                }
            }

            if(!loaded)
            {
                return;
            }

            eboot_info->stage = kEBootStageEBoot;
        }
        else
        {
            jmp_component_name = "eBEC";

            verbosef("[%T] going back into download mode\n");

            /* DFU download mode */
            size_t dfu_max = malloc_max_aligned(EMEX64_PAGE_SIZE);
            void *dfu_buf = memalign(EMEX64_PAGE_SIZE, dfu_max);
            if(dfu_buf == NULL)
            {
                printf("[%T] out of memory for DFU download buffer\n");
                return;
            }

            for(;;)
            {
                size_t dfu_size = 0;
                if(!udc_dfu_run((uint64_t)(uintptr_t)dfu_buf, dfu_max, &dfu_size, true))
                {
                    continue;
                }

                int err = img4_verify((const uint8_t *)dfu_buf, dfu_size, EBOOT_LOADER_IMAGE_EBEC_TYPE, &img4_root_master, &img4_this_device, &eboot_image, true);
                if(err != IMG4_OK)
                {
                    printf("[%T] DFU eBEC signature invalid: %s\n", img4_error(err));
                    continue;
                }

                verbosef("[%T] loaded eBEC (codesignature valid) at %p - %p\n", dfu_buf, (void *)((uint8_t *)dfu_buf + eboot_image.size));

                break;
            }

            eboot_info->stage = kEBootStageEBEC;
        }

        /* relocating eBoot to DRAM base */
        verbosef("[%T] moving %s to %p - %p\n", jmp_component_name, dram_base, (void *)((uint8_t *)dram_base + eboot_image.size));
        memmove((void *)dram_base, eboot_image.data, eboot_image.size);

        /* repopulate the boot info */
        info->memory_size = dram_size;
        info->image_start = dram_base;
        info->firmware_end = (uint64_t)__bss_end;
        info->image_end = dram_base + eboot_image.size;
        uintptr_t fb_addr = (uintptr_t)FB_ADDR(gui.fb);
        if(fb_addr)
        {
            info->screen_y = (uint64_t)(gui.line + (gui.column != 0)) * GUI_LINE_HEIGHT + GUI_MARGIN;
            info->fb_base = fb_addr;
            info->fb_width = gui.width;
            info->fb_height = gui.height;
            info->fb_stride = gui.width;
            info->fb_format = 1;
            info->gpu_regs = gui.gpu;
        }

        verbosef("[%T] jumping to %s entry (0x%lx)\n", jmp_component_name, dram_base);

        /* boot's into next stage hopefully */
        fw_jump(dram_base, info, eboot_info);

        return;
    }
    else if(eboot_info->stage == kEBootStageEBoot ||
            eboot_info->stage == kEBootStageEBEC)
    {
        bool success = gui_init_with_header(info);
        if(success)
        {
            put_register(gui_sink);
        }
        banner_output(eboot_info->stage);

        elf_symtab_t symtab;
        elf_symtab_init(&symtab);

        __eboot_malloc_init(info);

        if(eboot_info->stage == kEBootStageEBoot)
        {
            if(eboot_info->mode == kEBootModeRecovery)
            {
                eboot_switch_nonce_apnonce();
                eboot_recovery_mode_run(info, eboot_info, &symtab);
                eboot_switch_nonce_bootnonce();

                /*
                 * this means LLB never locked syscfg
                 * and LLBF and when we got here it
                 * means the users commited a
                 * "fsboot" command, so we shall
                 * lock it here...
                 */
                syscfg_lock();
                llbf_lock();
            }

            /* first open the boot disk */
            static struct disk boot_disk;
            if(!loader_open_disk(info->boot_device, info->boot_port, &boot_disk))
            {
                return;
            }

            static struct universal_fs_volume boot_volume;
            if(!loader_open_volume(&boot_disk, info->partition_lba, &boot_volume))
            {
                return;
            }

            /* now we load the images first, they must all be valid */
            struct img4_image logo_image;
            struct img4_image kernelcache_image;

            verbosef("[%T] loading img4 payloads\n");

            if(loader_load_img4(&boot_volume, EBOOT_LOADER_IMAGE_LOGO_PATH, EBOOT_LOADER_IMAGE_LOGO_TYPE, &logo_image, true) != IMG4_OK)
            {
                return;
            }

            bool ota_mode = nvram_ota_update_requested();

            info->ramdisk_base = 0;
            info->ramdisk_size = 0;

            if(ota_mode)
            {
                /* insane, now to see the OTA path OWO */
                static struct universal_fs_volume data_volume;
                if(!ota_open_data_volume(&boot_disk, info, &data_volume))
                {
                    printf("[%T] Cannot open Data volume\n");
                    return;
                }

                if(!ota_load_images(&data_volume, info, eboot_info, &kernelcache_image))
                {
                    printf("[%T] OTA boot failed\n");
                    return;
                }
            }
            else if(loader_load_img4(&boot_volume, EBOOT_LOADER_IMAGE_KCACHE_PATH, EBOOT_LOADER_IMAGE_KCACHE_TYPE, &kernelcache_image, true) != IMG4_OK)
            {
                return;
            }

            /* acting upon loaded images */
            verbosef("[%T] setting up img4 payloads\n");
            if(success)
            {
                verbosef("[%T] showing logo\n");
                const char *why = gui_draw_logo(logo_image.data, logo_image.size);
                if(why != 0)
                {
                    printf("[%T] failed to show logo: '%s'\n", why);
                    return;
                }
            }

            kernelcache_boot(&kernelcache_image, &symtab, info, eboot_info, info->ramdisk_base, info->ramdisk_size, ota_mode, false);
            /* should never return */
        }
        else if(eboot_info->stage == kEBootStageEBEC)
        {
            eboot_recovery_mode_run(info, eboot_info, &symtab);
        }
    }
}

#elif __SecureROM__

static size_t img4_der_size(const uint8_t *buf,
                            size_t max_len)
{
    if(max_len < 2 || buf[0] != 0x30)
    {
        return 0;
    }

    uint8_t len_byte = buf[1];
    if((len_byte & 0x80) == 0)
    {
        size_t total = 2 + (size_t)len_byte;
        return total <= max_len ? total : 0;
    }

    size_t num_octets = len_byte & 0x7f;
    if(num_octets == 0 || num_octets > 4 || max_len < 2 + num_octets)
    {
        return 0;
    }

    size_t content_len = 0;
    for(size_t i = 0; i < num_octets; i++)
    {
        content_len = (content_len << 8) | buf[2 + i];
    }

    size_t total = 2 + num_octets + content_len;
    return total <= max_len ? total : 0;
}

#define STACK_SIZE 0x4000UL

static void securerom_boot_into_next_stage(struct img4_image *next_image,
                                           struct blkdev *blk,
                                           uint32_t partition,
                                           const char *name_stage,
                                           EBootStage stage,
                                           EBootMode mode)
{
    uintptr_t exec_start = ((uint64_t)__bss_end + EMEX64_PAGE_SIZE - 1) & ~(uint64_t)(EMEX64_PAGE_SIZE - 1);

    /* moving image back to load address (forget the img4 container) */
    memmove((void *)exec_start, next_image->data, next_image->size);

    /* preparing boot header */
    struct e64_boot_info boot_info;
    char name[sizeof(boot_info.name)];
    uint64_t name_size = next_image->description_size < sizeof(name) - 1 ? next_image->description_size : sizeof(name) - 1;
    memcpy(name, next_image->description, name_size);
    name[name_size] = 0;

    memset(&boot_info, 0, sizeof(boot_info));
    boot_info.magic = E64BOOT_INFO_MAGIC;
    boot_info.version = E64BOOT_INFO_VERSION;
    boot_info.memory_size = mmio_read64(EMEX64_MC_REG_SIZE);
    boot_info.cores = (mmio_read64(EMEX64_APIC_REG_VERSION) >> 8) & 0xFF;
    boot_info.firmware_end = (uint64_t)__bss_end;
    boot_info.image_start = exec_start;
    boot_info.image_end = exec_start + next_image->size;
    memcpy(boot_info.name, name, sizeof(name));
    nvram_read_boot_args(boot_info.cmdline, sizeof(boot_info.cmdline));

    /* not universal information */
    if(blk != NULL)
    {
        boot_info.boot_device = blk->target.device;
        boot_info.boot_port = blk->target.port;
        boot_info.partition_lba = blk->target.partitions[partition].lba;
        boot_info.partition_sectors = blk->target.partitions[partition].sectors;
    }

    /* preparing eboot header */
    struct eboot_info eboot_info;
    memset(&eboot_info, 0, sizeof(eboot_info));
    eboot_info.magic = EBOOT_INFO_MAGIC;
    eboot_info.version = EBOOT_INFO_VERSION;
    eboot_info.stage = stage;
    eboot_info.mode = mode;
    memcpy(eboot_info.img4_nonce_hash, img4_this_device.nonce_hash, IMG4_NONCE_HASH_SIZE);
    memcpy(eboot_info.im4m_digest, next_image->im4m_digest, sizeof(eboot_info.im4m_digest));

    /* checking if verbose mode is enabled */
    const char *s = boot_info.cmdline;
    size_t n = sizeof(boot_info.cmdline);
    for(size_t i = 0; i < n && s[i] != 0;)
    {
        while(i < n && s[i] == ' ')
        {
            i++;
        }
        size_t start = i;
        while(i < n && s[i] != 0 && s[i] != ' ')
        {
            i++;
        }
        if(i - start == 2 && s[start] == '-' && s[start + 1] == 'v')
        {
            eboot_info.verbose = true;
        }
    }

    printf("[%T] jumping to %s entry (0x%lx)\n", name_stage, exec_start);
    fw_jump(exec_start, &boot_info, &eboot_info);
}

void securerom_main(void) __asm__("eboot_main");
void securerom_main(void)
{
    interrupt_init();
    interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, exception_handler);
    put_register(uart_sink);
    put_tlabel_set("SecureROM");
    verbose_set(true);  /* SecureROM shall be loud in UART */

    malloc_init((uintptr_t)__bss_end, (EMEX64_SRAM_END - STACK_SIZE) - (uintptr_t)__bss_end);

    banner_output();

    /* finding syscfg read-only data for crypto verification */
    if(!img4_bootstrap(NULL))
    {
        return;
    }

    eboot_switch_nonce_bootnonce();

    /* in what mode does the user want to boot? */
    EBootMode mode = wait_on_combo(2);
    printf("[%T] EBootMode: 0x%x\n", mode);
    if(mode == kEBootModeDFU)
    {
        goto dfu_mode;
    }

    if(llbf_is_available())
    {
        void *buffer = memalign(EMEX64_PAGE_SIZE, EMEX64_LLBF_SIZE);
        if(buffer == NULL)
        {
            printf("[%T] out of memory??? im oblivious?!\n");
            return;
        }
        printf("[%T] LLB buffer allocated (%p)\n", buffer);

        if(!llbf_read(buffer, EMEX64_LLBF_SIZE))
        {
            free(buffer);
            goto disk_mode;
        }

        size_t der_size = img4_der_size(buffer, EMEX64_LLBF_SIZE);
        if(der_size <= 0)
        {
            printf("[%T] LLB is no valid DER\n");
            free(buffer);
            goto disk_mode;
        }
        printf("[%T] LLB DER size is %zu bytes\n", der_size);

        struct img4_image llb_image;
        int err = img4_verify((const uint8_t *)buffer, der_size, EBOOT_LOADER_IMAGE_LLB_TYPE, &img4_root_master, &img4_this_device, &llb_image, false);
        if(err != IMG4_OK)
        {
            free(buffer);
            printf("[%T] LLB %s, not loading it\n", img4_error(err));
            goto disk_mode;
        }

        /* booting into LLB */
        securerom_boot_into_next_stage(&llb_image, 0, 0, "LLB", kEBootStageLLB, mode);

        free(buffer);
    }

disk_mode:
    /* bring PCIe controller to life */
    if(pcie_init() <= 0)
    {
        return;
    }

    /* each driver registers their block device */
    nvme_init();
    sata_init();
    usb_init();

    /* trying to boot from each block device */
    int blkc = blk_count();
    for(int i = 0; i < blkc; i++)
    {
        struct blkdev *d = blk_get(i);
        if(d == NULL)
        {
            continue;
        }

        /* finally the modern loader */
        struct disk disk;
        if(!loader_open_disk(d->target.device, d->target.port, &disk))
        {
            continue;
        }

        /* trying to boot from each partition of the block device */
        for(uint32_t j = 0; j < BLK_MAX_PARTITIONS && d->target.partitions[i].sectors > 0; i++)
        {
            /* we gotta get the LLB (LowLevelBootloader) */
            struct universal_fs_volume boot_volume;
            struct img4_image llb_image;
            if(!loader_open_volume(&disk, d->target.partitions[j].lba, &boot_volume) ||
               loader_load_img4(&boot_volume, EBOOT_LOADER_IMAGE_LLB_PATH, EBOOT_LOADER_IMAGE_LLB_TYPE, &llb_image, false) != IMG4_OK)
            {
                continue;
            }

            /* booting into LLB */
            securerom_boot_into_next_stage(&llb_image, d, j, "LLB", kEBootStageLLB, mode);
        }
    }

    /* ouweeeeee */
    printf("[%T] no bootable disk found, fallback into DFU download mode\n");

dfu_mode:
    eboot_switch_nonce_apnonce();

    /* DFU download mode */
    size_t dfu_max = malloc_max_aligned(EMEX64_PAGE_SIZE);
    void *dfu_buf = memalign(EMEX64_PAGE_SIZE, dfu_max);
    if(dfu_buf == NULL)
    {
        printf("[%T] out of memory for DFU download buffer\n");
        return;
    }

    for(;;)
    {
        size_t dfu_size = 0;
        if(!udc_dfu_run((uint64_t)(uintptr_t)dfu_buf, dfu_max, &dfu_size, false))
        {
            continue;
        }

        struct img4_image ebss_image;
        int err = img4_verify((const uint8_t *)dfu_buf, dfu_size, EBOOT_LOADER_IMAGE_EBSS_TYPE, &img4_root_master, &img4_this_device, &ebss_image, false);
        if(err != IMG4_OK)
        {
            printf("[%T] DFU eBSS signature invalid: %s\n", img4_error(err));
            continue;
        }

        verbosef("[%T] loaded eBSS (codesignature valid) at %p - %p\n", dfu_buf, (void *)((uint8_t *)dfu_buf + dfu_size));

        /* booting into eBSS */
        securerom_boot_into_next_stage(&ebss_image, NULL, 0, "eBSS", kEBootStageEBSS, kEBootModeRecovery);
    }
}

#endif /* !__SecureROM__ */
