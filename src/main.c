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
#include <fw.h>
#include <EmexToolchain/Boot/e64boot.h>
#include <config.h>
#include <loader/root.h>
#include <loader/loader.h>
#include <loader/image.h>
#include <libimg4pq/img4.h>
#include <loader/elfreloc.h>
#include <io/udc.h>
#include <io/disk.h>
#include <io/uart.h>
#include <io/pcie.h>
#include <io/blk.h>
#include <io/nvme.h>
#include <io/sata.h>
#include <io/usb.h>
#include <fs/fat.h>
#include <interrupt.h>
#include <display.h>
#include <nvram.h>
#include <string.h>
#include <stdio.h>
#include <boot/header.h>
#include <libimg4pq/crypto/shake256.h>
#include <stdlib.h>
#include <gui.h>
#include <banner.h>
#include <syscfg.h>
#include <dram.h>
#include <firebloom.h>
#include <kcboot.h>
#include <recovery.h>

/* entry points */
void eboot_main(struct e64_boot_info *info, struct eboot_info *eboot_info) __asm__("eboot_main");
void securerom_main(void) __asm__("eboot_main");

const char *tlabel_table[kEBootStageCount] = {
    [kEBootStageLLB] = "LLB",
    [kEBootStageEBoot] = "eBoot",
    [kEBootStageEBSS] = "eBSS",
    [kEBootStageEBEC] = "eBEC",
};

#if !__SecureROM__

static uint32_t ota_rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t ota_rd64(const uint8_t *p)
{
    return ota_rd32(p) | ((uint64_t)ota_rd32(p + 4) << 32);
}

static struct {
    struct disk *disk;
    uint64_t first;
    uint64_t last;
} ota_data;

static int ota_data_read(void *,
                         uint64_t lba,
                         uint32_t count,
                         void *buffer)
{
    if(!count || lba < ota_data.first || lba > ota_data.last || count - 1 > ota_data.last - lba)
    {
        return DISK_ERR_IO;
    }
    return disk_read(ota_data.disk, lba, count, buffer);
}

static bool ota_open_data_volume(struct disk *disk,
                                 struct e64_boot_info *info,
                                 struct universal_fs_volume *volume)
{
    static const uint8_t data_name[] = { 'D', 0, 'a', 0, 't', 0, 'a', 0, 0, 0 };
    static const uint8_t empty_guid[16] = {0};

    uint8_t sector[512] __attribute__((aligned(64)));
    if(disk_read(disk, 1, 1, sector) != DISK_OK)
    {
        printf("[%T] Cannot read GPT header\n");
        return false;
    }

    if(memcmp(sector, "EFI PART", 8) != 0)
    {
        printf("[%T] Invalid GPT signature\n");
        return false;
    }

    uint64_t first_usable = ota_rd64(sector + 40);
    uint64_t last_usable = ota_rd64(sector + 48);
    uint64_t table_lba = ota_rd64(sector + 72);

    uint32_t entries = ota_rd32(sector + 80);
    uint32_t entry_size = ota_rd32(sector + 84);

    if(!entries || entries > 1024 ||
       entry_size < 128 || entry_size > 512 ||
       512 % entry_size ||
       first_usable > last_usable ||
       table_lba < 2 || table_lba >= first_usable)
    {
        printf("[%T] Invalid GPT geometry\n");
        return false;
    }

    uint64_t table_sectors = ((uint64_t)entries * entry_size + 511) / 512;
    if(table_sectors > first_usable - table_lba)
    {
        return false;
    }

    bool found = false;
    uint64_t first = 0, last = 0;

    for(uint32_t i = 0; i < entries; i++)
    {
        uint32_t offset = (i * entry_size) % 512;
        uint64_t lba = table_lba + (i * entry_size) / 512;
        if(offset == 0)
        {
            if(disk_read(disk, lba, 1, sector) != DISK_OK)
            {
                return false;
            }
        }

        const uint8_t *entry = sector + offset;
        if(memcmp(entry, empty_guid, 16) == 0)
        {
            continue;
        }

        if(memcmp(entry + 56, data_name, sizeof(data_name)) != 0)
        {
            continue;
        }

        if(found)
        {
            printf("[%T] Duplicate Data partition\n");
            return false;
        }

        first = ota_rd64(entry + 32);
        last = ota_rd64(entry + 40);

        if(first < first_usable ||
           last > last_usable ||
           last < first ||
           last == UINT64_MAX ||
           (info->partition_lba >= first &&
           info->partition_lba <= last))
        {
            printf("[%T] Invalid Data partition\n");
            return false;
        }

        found = true;
    }

    if(!found)
    {
        printf("[%T] Data partition not found\n");
        return false;
    }

    verbosef("[%T] Data partition at LBA %llu\n", (unsigned long long)first);

    ota_data.disk = disk;
    ota_data.first = first;
    ota_data.last = last;

    memset(volume, 0, sizeof(*volume));

    int err = ext4_mount_at(&volume->ext4, ota_data_read, NULL, first);
    if(err != EXT4_OK)
    {
        printf("[%T] Data ext4 mount failed: %d\n", err);
        return false;
    }

    volume->type = kUniversalFSTypeEXT4;
    verbosef("[%T] Data volume mounted\n");
    return true;
}

static bool ota_load_images(struct universal_fs_volume *volume,
                            struct e64_boot_info *info,
                            struct eboot_info *einfo,
                            struct img4_image *kernelcache)
{
    struct img4_image ramdisk;
    struct img4_image bman;

    verbosef("[%T] entering OTA update mode\n");

    uint8_t nonce[NVRAM_NONCE_BYTES];
    nvram_read_nonce(nonce);
    shake256(img4_this_device.nonce_hash, IMG4_NONCE_HASH_SIZE, nonce, sizeof(nonce));

    /*
     * authenticate the new update manifest against the root,
     * device identity and pending nonce.
     */
    if(loader_load_img4(volume, "/SoftwareUpdate/prepared/UpdateBootManifest.img4", EBOOT_LOADER_IMAGE_BOOTMANIFEST_TYPE, &bman, false) != IMG4_OK)
    {
        printf("[%T] OTA manifest rejected\n");
        return false;
    }

    if(bman.size != IMG4_DIGEST_SIZE || bman.kbag_count != 0)
    {
        printf("[%T] Invalid OTA manifest authorization\n");
        return false;
    }

    /*
     * pin subsequent update images to the authenticated
     * UpdateManifest rather than the installed BootManifest.
     */
    memcpy(img4_this_device.im4m_digest, bman.im4m_digest, IMG4_DIGEST_SIZE);
    if(loader_load_img4(volume, "/SoftwareUpdate/prepared/UpdateKernelCache.img4", EBOOT_LOADER_IMAGE_RESTOREKCACHE_TYPE, kernelcache, true) != IMG4_OK)
    {
        printf("[%T] UpdateKernelCache rejected\n");
        return false;
    }

    if(loader_load_img4(volume, "/SoftwareUpdate/prepared/UpdateRamDisk.img4", EBOOT_LOADER_IMAGE_RESTORERAMDISK_TYPE, &ramdisk, true) != IMG4_OK)
    {
        printf("[%T] UpdateRamDisk rejected\n");
        return false;
    }

    if(memcmp(kernelcache->im4m_digest, bman.im4m_digest, IMG4_DIGEST_SIZE) != 0 ||
       memcmp(ramdisk.im4m_digest, bman.im4m_digest, IMG4_DIGEST_SIZE) != 0)
    {
        printf("[%T] OTA manifest mismatch\n");
        return false;
    }

    if(ramdisk.size == 0 ||
       ramdisk.size > SIZE_MAX)
    {
        return false;
    }

    void *rdsk_buf = memalign(EMEX64_PAGE_SIZE, (size_t)ramdisk.size);
    if(rdsk_buf == NULL)
    {
        printf("[%T] Cannot allocate UpdateRamDisk\n");
        return false;
    }

    memmove(rdsk_buf, ramdisk.data, (size_t)ramdisk.size);

    info->ramdisk_base = (uint64_t)(uintptr_t)rdsk_buf;
    info->ramdisk_size = ramdisk.size;

    memset(info->cmdline, 0, sizeof(info->cmdline));
    memcpy(einfo->install_im4m_digest, bman.data, IMG4_DIGEST_SIZE);

    einfo->im4m_flags |= EBOOT_IM4M_INSTALL;

    verbosef("[%T] UpdateRamDisk loaded at %p, size=%llu\n", rdsk_buf, (unsigned long long)ramdisk.size);

    return true;
}

void eboot_main(struct e64_boot_info *info,
                struct eboot_info *eboot_info)
{
    interrupt_init();
    interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, exception_handler);
    put_set(uart_putc);
    put_tlabel_set("prestage");

    if(info == NULL || info->magic != E64BOOT_INFO_MAGIC)
    {
        printf("[%T] earlier stage gave no valid boot info\n");
        goto fail;
    }

    if(eboot_info == NULL || eboot_info->magic != EBOOT_INFO_MAGIC || eboot_info->version < 3)
    {
        printf("[%T] earlier stage gave no valid eboot info\n");
        goto fail;
    }

    /* setting verbose mode */
    verbose_set(eboot_info->verbose);

    if(eboot_info->version < EBOOT_INFO_VERSION)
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

    put_tlabel_set(tlabel_table[eboot_info->stage]);

    /* finding syscfg read-only data for crypto verification */
    img4_this_device.chip = syscfg_get_cpid();
    img4_this_device.ecid = syscfg_get_ecid();
    img4_this_device.board = syscfg_get_bdid();
    img4_this_device.epoch = syscfg_get_cepo();
    if(img4_this_device.ecid == 0)
    {
        printf("[%T] ECID is null which is illegal\n");
        goto fail;
    }

    memcpy(img4_this_device.nonce_hash, eboot_info->img4_nonce_hash, IMG4_NONCE_HASH_SIZE);
    memcpy(img4_this_device.im4m_digest, eboot_info->im4m_digest, IMG4_DIGEST_SIZE);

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
            goto fail;
        }

        /* hello framebuffer basically */
        bool gui_is_up = gui_init();
        if(gui_is_up)
        {
            put2_set(gui_putc);
        }

        put_banner(eboot_info->stage);
        verbosef("[%T] DRAM trained (base=0x%llx size=%llu MiB eye=0x%llx)\n", (unsigned long long)dram_base, (unsigned long long)(dram_size >> 20), (unsigned long long)dram_eye);

        uint64_t heap_end = fw_ram_end();
        uint64_t fb_addr = (uint64_t)FB_ADDR(gui.fb);
        if(fb_addr > dram_base && fb_addr < heap_end)
        {
            heap_end = fb_addr;
        }
        if(heap_end <= dram_base)
        {
            printf("[%T] invalid DRAM heap layout\n");
            goto fail;
        }
        malloc_init(dram_base, heap_end - dram_base);

        /* for the eBoot load stage */
        struct img4_image eboot_image;
        const char *jmp_component_name = NULL;

        if(eboot_info->stage == kEBootStageLLB)
        {
            syscfg_lock();

            jmp_component_name = "eBoot";

            /* first open the boot disk */
            static struct disk boot_disk;
            if(!loader_open_disk(info->boot_device, info->boot_port, &boot_disk))
            {
                goto fail;
            }

            static struct universal_fs_volume boot_volume;
            if(!loader_open_volume(&boot_disk, info->partition_lba, &boot_volume))
            {
                goto fail;
            }

            verbosef("[%T] loading eBoot img4 payload\n");

            if(loader_load_img4(&boot_volume, EBOOT_LOADER_IMAGE_EBOOT_PATH, EBOOT_LOADER_IMAGE_EBOOT_TYPE, &eboot_image, true) != IMG4_OK)
            {
                goto fail;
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
                goto fail;
            }

            for(;;)
            {
                size_t dfu_size = 0;
                if(!udc_dfu_run((uint64_t)(uintptr_t)dfu_buf, dfu_max, &dfu_size))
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

        goto fail;
    }
    else if(eboot_info->stage == kEBootStageEBoot ||
            eboot_info->stage == kEBootStageEBEC)
    {
        bool success = gui_init_with_header(info);
        if(success)
        {
            put2_set(gui_putc);
        }
        put_banner(eboot_info->stage);

        elf_symtab_t symtab;
        elf_symtab_init(&symtab);

        uint64_t heap_start = ((uint64_t)(uintptr_t)__eboot_end + EMEX64_PAGE_SIZE - 1) & ~(uint64_t)(EMEX64_PAGE_SIZE - 1);
        uint64_t ram_end = fw_ram_end();

        if(info->fb_base != 0 && info->fb_base > heap_start && info->fb_base < ram_end)
        {
            ram_end = info->fb_base;
        }

        if(ram_end <= heap_start)
        {
            printf("[%T] invalid memory layout\n");
            goto fail;
        }

        malloc_init((uintptr_t)heap_start, (size_t)(ram_end - heap_start));

        if(eboot_info->stage == kEBootStageEBoot)
        {
            /* first open the boot disk */
            static struct disk boot_disk;
            if(!loader_open_disk(info->boot_device, info->boot_port, &boot_disk))
            {
                goto fail;
            }

            static struct universal_fs_volume boot_volume;
            if(!loader_open_volume(&boot_disk, info->partition_lba, &boot_volume))
            {
                goto fail;
            }

            /* now we load the images first, they must all be valid */
            struct img4_image logo_image;
            struct img4_image kernelcache_image;

            verbosef("[%T] loading img4 payloads\n");

            if(loader_load_img4(&boot_volume, EBOOT_LOADER_IMAGE_LOGO_PATH, EBOOT_LOADER_IMAGE_LOGO_TYPE, &logo_image, true) != IMG4_OK)
            {
                goto fail;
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
                    goto fail;
                }

                if(!ota_load_images(&data_volume, info, eboot_info, &kernelcache_image))
                {
                    printf("[%T] OTA boot failed\n");
                    goto fail;
                }
            }
            else if(loader_load_img4(&boot_volume, EBOOT_LOADER_IMAGE_KCACHE_PATH, EBOOT_LOADER_IMAGE_KCACHE_TYPE, &kernelcache_image, true) != IMG4_OK)
            {
                goto fail;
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
                    goto fail;
                }
            }

            kernelcache_boot(&kernelcache_image, &symtab, info, eboot_info, info->ramdisk_base, info->ramdisk_size, ota_mode, false);
            /* should never return */
        }
        else if(eboot_info->stage == kEBootStageEBEC)
        {
            /* reserve half of free DRAM for USB uploads so ramdisk + kernel fit alongside it */
            size_t upload_capacity = (malloc_max_aligned(EMEX64_PAGE_SIZE) / 2) & ~(size_t)(EMEX64_PAGE_SIZE - 1);
            void *upload_buf = memalign(EMEX64_PAGE_SIZE, upload_capacity);
            if(upload_buf == NULL)
            {
                printf("[%T] out of memory for recovery upload buffer\n");
                goto fail;
            }

            struct recovery_context ctx = {
                .info = info,
                .einfo = eboot_info,
                .symtab = &symtab,
                .upload_buf = upload_buf,
            };

            verbosef("[%T] upload buffer: %p (capacity=%llu)\n", upload_buf, (unsigned long long)upload_capacity);

            /* zero out cmdline before doing anything */
            memset(info->cmdline, 0, sizeof(info->cmdline));

            udc_recovery_run((uintptr_t)upload_buf, upload_capacity, recovery_command, &ctx);
        }
    }

fail:
    for(;;)
    {
        __asm__ __volatile__("hlt");
    }
}

#elif __SecureROM__

#define STACK_SIZE 0x4000UL

static void securerom_boot_into_next_stage(struct img4_image *next_image,
                                           struct blkdev *blk,
                                           uint32_t partition,
                                           const char *name_stage,
                                           EBootStage stage)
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

void securerom_main(void)
{
    interrupt_init();
    interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, exception_handler);
    put_set(uart_putc);
    put_tlabel_set("SecureROM");
    verbose_set(true);  /* SecureROM shall be loud in UART */

    malloc_init((uintptr_t)__bss_end, (EMEX64_SRAM_END - STACK_SIZE) - (uintptr_t)__bss_end);

    put_banner();

    /* finding syscfg read-only data for crypto verification */
    img4_this_device.chip = syscfg_get_cpid();
    img4_this_device.ecid = syscfg_get_ecid();
    img4_this_device.board = syscfg_get_bdid();
    img4_this_device.epoch = syscfg_get_cepo();
    if(img4_this_device.ecid == 0)
    {
        printf("[%T] ECID is null which is illegal\n");
        return;
    }
    else
    {
        printf("[%T] ECID: 0x%llx\n", img4_this_device.ecid);
    }

    /* bring PCIe controller to life */
    if(pcie_init() <= 0)
    {
        return;
    }

    /* each driver registers their block device */
    nvme_init();
    sata_init();
    usb_init();

    /* initializing ApNonce generator if needed */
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
        mmio_write64(NVRAM_BASE + NVRAM_REG_AP_NONCE_GENERATOR, nonce_generator);

        /* writing new number */
        nonce_generator = mmio_read64(NVRAM_BASE + NVRAM_REG_AP_NONCE_GENERATOR);

        /* checking if nonce generator value is non zero */
        if(nonce_generator == 0)
        {
            printf("[%T] ApNonce generator is still 0 which is illegal\n");
            return;
        }
    }

    /* initializing installed boot personalization */
    uint8_t nonce[NVRAM_NONCE_BYTES];
    uint8_t hash[IMG4_NONCE_HASH_SIZE];
    nvram_read_boot_nonce(nonce);
    shake256(hash, sizeof(hash), nonce, sizeof(nonce));
    memcpy(img4_this_device.nonce_hash, hash, sizeof(hash));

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
            securerom_boot_into_next_stage(&llb_image, d, j, "LLB", kEBootStageLLB);
        }
    }

    /* ouweeeeee */
    printf("[%T] no bootable disk found, fallback into DFU download mode\n");

    /* initializing DFU personalization =3 */
    if(nvram_generate_nonce())
    {
        printf("[%T] ApNonce generation failed\n");
        return;
    }
    nvram_read_nonce(nonce);
    shake256(hash, sizeof(hash), nonce, sizeof(nonce));
    memcpy(img4_this_device.nonce_hash, hash, sizeof(hash));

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
        if(!udc_dfu_run((uint64_t)(uintptr_t)dfu_buf, dfu_max, &dfu_size))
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
        securerom_boot_into_next_stage(&ebss_image, NULL, 0, "eBSS", kEBootStageEBSS);
    }
}

#endif /* !__SecureROM__ */
