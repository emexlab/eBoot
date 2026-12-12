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

#include <EmexToolchain/Boot/e64boot.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <fw.h>
#include <config.h>
#include <logo.h>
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
#include <export.h>
#include <build_version.h>
#include <interrupt.h>
#include <display.h>
#include <put.h>
#include <nvram.h>
#include <string.h>
#include <stdio.h>
#include <boot/header.h>
#include <libimg4pq/crypto/shake256.h>
#include <boot/boot_args_policy.h>
#include <stdlib.h>
#include <gui.h>
#include <banner.h>
#include <platform.h>

#if __eBoot__ || __eBEC__

extern const uint64_t __eboot_end[] __attribute__((visibility("hidden")));

static void img4_handoff(struct eboot_info *einfo,
                         const struct img4_image *image,
                         bool keep_install)
{
    if(einfo->version < 2)
    {
        return;
    }

    einfo->im4m_flags = EBOOT_IM4M_CURRENT | (keep_install ? (einfo->im4m_flags & EBOOT_IM4M_INSTALL) : 0);
    einfo->img4_ecid = img4_this_device.ecid;
    einfo->img4_epoch = img4_this_device.epoch;
    einfo->img4_chip = img4_this_device.chip;
    einfo->img4_board = img4_this_device.board;
    memcpy(einfo->img4_nonce_hash, img4_this_device.nonce_hash, 64);
    memcpy(einfo->im4m_digest, image->im4m_digest, 64);
    if(!(einfo->im4m_flags & EBOOT_IM4M_INSTALL))
    {
        memset(einfo->install_im4m_digest, 0, 64);
    }
}

#if __eBEC__

struct recovery_context {
    struct e64_boot_info *info;
    struct eboot_info *einfo;
    elf_symtab_t *symtab;
    void *upload_buf;
    void *ramdisk_buf;
    uint64_t ramdisk_base;
    uint64_t ramdisk_size;
    uint8_t im4m_digest[IMG4_DIGEST_SIZE];
};

static bool boot_args_allowed(const char *args)
{
    while(*args)
    {
        while(*args == ' ')
        {
            args++;
        }

        if(!*args)
        {
            break;
        }

        const char *start = args;

        while(*args && *args != ' ')
        {
            args++;
        }

        size_t length = args - start;
        bool allowed = false;

        for(size_t i = 0; allowed_boot_args[i]; i++)
        {
            const char *entry = allowed_boot_args[i];

            if(strlen(entry) == length &&
               memcmp(start, entry, length) == 0)
            {
                allowed = true;
                break;
            }
        }

        if(!allowed)
        {
            return false;
        }
    }

    return true;
}

static int recovery_command(const char *command,
                            const uint8_t *upload,
                            size_t size,
                            char *reply,
                            size_t reply_cap,
                            void *opaque)
{
    verbosef("[" __target_label__ "] command='%s', size=%llu\n", command, (unsigned long long)size);

    if(strncmp(command, "boot-args", 9) == 0 && (command[9] == ' ' || command[9] == '\0'))
    {
        struct recovery_context *ctx = opaque;

        if(ctx == NULL || ctx->info == NULL)
        {
            return -1;
        }

        const char *args = command + 9;

        if(!boot_args_allowed(args))
        {
            printf("[" __target_label__ "] unauthorized boot arguments rejected\n");
            return -1;
        }

        while(*args == ' ')
        {
            args++;
        }

        size_t args_len = strlen(args);

        if(args_len >= sizeof(ctx->info->cmdline))
        {
            printf("[" __target_label__ "] boot arguments too long\n");
            return -1;
        }

        memset(ctx->info->cmdline, 0, sizeof(ctx->info->cmdline));
        memcpy(ctx->info->cmdline, args, args_len);

        verbosef("[" __target_label__ "] boot-args: '%s'\n", ctx->info->cmdline);

        return 0;
    }
    else if(strcmp(command, "setpicture 0") == 0)
    {
        if(upload == NULL || size == 0)
        {
            printf("[" __target_label__ "] no image uploaded\n");
            return -1;
        }

        struct img4_image image;
        int err = img4_verify(upload, size, EBOOT_LOADER_IMAGE_LOGO_TYPE, &img4_root_master, &img4_this_device, &image, true);

        if(err != IMG4_OK)
        {
            printf("[" __target_label__ "] logo rejected: %s\n", img4_error(err));
            return -1;
        }
        verbosef("[" __target_label__ "] logo signature valid\n");

        const char *why = gui_draw_logo(image.data, image.size);
        if(why != NULL)
        {
            printf("[" __target_label__ "] logo error: %s\n", why);
            return -1;
        }
        verbosef("[" __target_label__ "] logo displayed\n");
        return 0;
    }
    else if(strcmp(command, "boot-manifest") == 0)
    {
        struct recovery_context *ctx = opaque;
        struct img4_image image;
        if(!ctx || !ctx->einfo || ctx->einfo->magic != EBOOT_INFO_MAGIC || ctx->einfo->version != EBOOT_INFO_VERSION)
        {
            return -1;
        }

        ctx->einfo->im4m_flags &= ~EBOOT_IM4M_INSTALL;
        memset(ctx->einfo->install_im4m_digest, 0, 64);
        if(!upload || !size || img4_verify(upload, size, EBOOT_LOADER_IMAGE_BOOTMANIFEST_TYPE, &img4_root_master, &img4_this_device, &image, true) != IMG4_OK || image.size != 64 || image.kbag_count != 0)
        {
            printf("[" __target_label__ "] install manifest authorization rejected\n");
            return -1;
        }

        memcpy(ctx->einfo->install_im4m_digest, image.data, 64);
        ctx->einfo->im4m_flags |= EBOOT_IM4M_INSTALL;
        verbosef("[" __target_label__ "] install manifest authorized\n");

        return 0;
    }
    else if(strcmp(command, "bootx") == 0)
    {
        struct recovery_context *ctx = opaque;
        if(ctx == NULL || upload == NULL || size == 0)
        {
            printf("[" __target_label__ "] no kernelcache uploaded\n");
            return -1;
        }

        struct img4_image image;
        int err = img4_verify(upload, size, EBOOT_LOADER_IMAGE_RESTOREKCACHE_TYPE, &img4_root_master, &img4_this_device, &image, true);
        if(err != IMG4_OK)
        {
            printf("[" __target_label__ "] kernelcache rejected: %s\n", img4_error(err));
            return -1;
        }

        verbosef("[" __target_label__ "] kernelcache signature valid\n");
        verbosef("[" __target_label__ "] relocating kernelcache\n");

        size_t arena_cap = malloc_max_aligned(EMEX64_PAGE_SIZE);
        void *kernel_arena = memalign(EMEX64_PAGE_SIZE, arena_cap);
        if(kernel_arena == NULL)
        {
            printf("[" __target_label__ "] out of memory for kernelcache\n");
            return -1;
        }

        uint64_t kernel_load_start = (uint64_t)(uintptr_t)kernel_arena;
        uint64_t kernel_cursor = kernel_load_start;
        uint64_t kernel_limit = kernel_load_start + arena_cap;

        elf_image_t kernel_img;
        const char *missing_sym = 0;
        const char *reloc_err = elfreloc_load_ex(image.data, image.size, &kernel_cursor, kernel_limit, ctx->symtab, &kernel_img, &missing_sym);

        if(reloc_err != NULL)
        {
            free(kernel_arena);
            printf("[" __target_label__ "] relocation failed: %s (%s)\n", reloc_err, missing_sym ? missing_sym : "none");
            return -1;
        }

        if(kernel_img.span == 0 || kernel_img.base < kernel_load_start ||
           kernel_img.base >= kernel_limit || kernel_img.span > kernel_limit - kernel_img.base ||
           kernel_img.entry < kernel_img.base || kernel_img.entry - kernel_img.base >= kernel_img.span)
        {
            free(kernel_arena);
            printf("[" __target_label__ "] invalid kernel memory layout\n");
            return -1;
        }

        size_t used = (size_t)(kernel_cursor - kernel_load_start);
        void *ptr = realloc(kernel_arena, used > 0 ? used : EMEX64_PAGE_SIZE);
        if(ptr == NULL)
        {
            free(kernel_arena);
            printf("[" __target_label__ "] failed to reallocate kernel arena\n");
            return -1;
        }
        if(ptr != kernel_arena)
        {
            free(ptr);
            printf("[" __target_label__ "] kernel arena relocated unexpectedly\n");
            return -1;
        }

        verbosef("[" __target_label__ "] kernel base: 0x%llx\n", (unsigned long long)kernel_img.base);
        verbosef("[" __target_label__ "] kernel entry: 0x%llx\n", (unsigned long long)kernel_img.entry);
        verbosef("[" __target_label__ "] kernel span: 0x%llx\n", (unsigned long long)kernel_img.span);

        elf_symtab_add_image(ctx->symtab, &kernel_img);

        ctx->info->image_start = kernel_img.base;
        ctx->info->image_end = kernel_img.base + kernel_img.span;
        ctx->info->ramdisk_base = ctx->ramdisk_base;
        ctx->info->ramdisk_size = ctx->ramdisk_size;

        if(ctx->ramdisk_size != 0)
        {
            verbosef("[" __target_label__ "] passing ramdisk at %p, size=%llu\n", (void *)(uintptr_t)ctx->ramdisk_base, (unsigned long long)ctx->ramdisk_size);
        }

        verbosef("[" __target_label__ "] booting kernelcache at %p\n", (void *)(uintptr_t)kernel_img.entry);
        img4_handoff(ctx->einfo, &image, true);
        free(ctx->upload_buf);
        udc_detach();
        fw_jump(kernel_img.entry, ctx->info, ctx->einfo);

        return -1;
    }
    else if(strcmp(command, "ramdisk") == 0)
    {
        struct recovery_context *ctx = opaque;

        if(!ctx || !upload || !size)
        {
            return -1;
        }

        struct img4_image image;
        int err = img4_verify(upload, size, EBOOT_LOADER_IMAGE_RESTORERAMDISK_TYPE, &img4_root_master, &img4_this_device, &image, true);
        if(err != IMG4_OK)
        {
            printf("[" __target_label__ "] ramdisk rejected: %s\n", img4_error(err));
            return -1;
        }

        if(image.size == 0 || image.size > SIZE_MAX)
        {
            printf("[" __target_label__ "] invalid ramdisk size\n");
            return -1;
        }

        verbosef("[" __target_label__ "] ramdisk signature valid\n");

        free(ctx->ramdisk_buf);
        ctx->ramdisk_buf = NULL;
        ctx->ramdisk_base = 0;
        ctx->ramdisk_size = 0;

        void *rdsk_buf = memalign(EMEX64_PAGE_SIZE, (size_t)image.size);
        if(rdsk_buf == NULL)
        {
            printf("[" __target_label__ "] out of memory for ramdisk (%llu bytes)\n", (unsigned long long)image.size);
            return -1;
        }

        memmove(rdsk_buf, image.data, (size_t)image.size);

        ctx->ramdisk_buf = rdsk_buf;
        ctx->ramdisk_base = (uint64_t)(uintptr_t)rdsk_buf;
        ctx->ramdisk_size = image.size;

        verbosef("[" __target_label__ "] ramdisk loaded at %p, size=%llu\n", rdsk_buf, (unsigned long long)ctx->ramdisk_size);
        return 0;
    }
    else if(strncmp(command, "getenv", 6) == 0 && (command[6] == ' ' || command[6] == '\0'))
    {
        const char *var = command + 6;
        while(*var == ' ')
        {
            var++;
        }

        const char *val = NULL;
        if(strcmp(var, "build-version") == 0)
        {
            val = EBOOT_BUILD_TAG;
        }
        else if(strcmp(var, "build-style") == 0)
        {
            val = "RELEASE";
        }

        if(val != NULL && reply != NULL && reply_cap > 0)
        {
            size_t len = strlen(val);
            if(len >= reply_cap)
            {
                len = reply_cap - 1;
            }
            memcpy(reply, val, len);
            reply[len] = '\0';
        }

        return 0;
    }
    else if(strncmp(command, "setenv ", 7) == 0)
    {
        const char *var = command + 7;
        while(*var == ' ')
        {
            var++;
        }

        if(strncmp(var, "boot-args ", 10) == 0 || strncmp(var, "restore-boot-args ", 18) == 0)
        {
            struct recovery_context *ctx = opaque;
            if(ctx == NULL || ctx->info == NULL)
            {
                return -1;
            }

            const char *val = strchr(var, ' ');
            while(val && *val == ' ')
            {
                val++;
            }

            size_t len = val ? strlen(val) : 0;
            if(len >= sizeof(ctx->info->cmdline))
            {
                return -1;
            }

            if(!val || !boot_args_allowed(val))
            {
                printf("[" __target_label__ "] unauthorized boot arguments rejected\n");
                return -1;
            }

            memset(ctx->info->cmdline, 0, sizeof(ctx->info->cmdline));
            if(len > 0)
            {
                memcpy(ctx->info->cmdline, val, len);
            }
        }

        return 0;
    }
    else if(strcmp(command, "saveenv") == 0 || strcmp(command, "clearenv") == 0)
    {
        return 0;
    }
    else if(strcmp(command, "reset") == 0 || strcmp(command, "reboot") == 0)
    {
        udc_detach();
        return 1;
    }

    return -1;
}

#endif /* __eBEC__ */

#if __eBoot__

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
        printf("[eBoot] Cannot read GPT header\n");
        return false;
    }

    if(memcmp(sector, "EFI PART", 8) != 0)
    {
        printf("[eBoot] Invalid GPT signature\n");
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
        printf("[eBoot] Invalid GPT geometry\n");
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
            printf("[eBoot] Duplicate Data partition\n");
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
            printf("[eBoot] Invalid Data partition\n");
            return false;
        }

        found = true;
    }

    if(!found)
    {
        printf("[eBoot] Data partition not found\n");
        return false;
    }

    verbosef("[eBoot] Data partition at LBA %llu\n", (unsigned long long)first);

    ota_data.disk = disk;
    ota_data.first = first;
    ota_data.last = last;

    memset(volume, 0, sizeof(*volume));

    int err = ext4_mount_at(&volume->ext4, ota_data_read, NULL, first);
    if(err != EXT4_OK)
    {
        printf("[eBoot] Data ext4 mount failed: %d\n", err);
        return false;
    }

    volume->type = kUniversalFSTypeEXT4;
    verbosef("[eBoot] Data volume mounted\n");
    return true;
}

static bool ota_load_images(struct universal_fs_volume *volume,
                            struct e64_boot_info *info,
                            struct eboot_info *einfo,
                            struct img4_image *kernelcache)
{
    struct img4_image ramdisk;
    struct img4_image bman;

    verbosef("[eBoot] entering OTA update mode\n");

    uint8_t nonce[NVRAM_NONCE_BYTES];
    nvram_read_nonce(nonce);
    shake256(img4_this_device.nonce_hash, IMG4_NONCE_HASH_SIZE, nonce, sizeof(nonce));

    /*
     * authenticate the new update manifest against the root,
     * device identity and pending nonce.
     */
    if(loader_load_img4(volume, "/SoftwareUpdate/prepared/UpdateBootManifest.img4", EBOOT_LOADER_IMAGE_BOOTMANIFEST_TYPE, &bman, false) != IMG4_OK)
    {
        printf("[eBoot] OTA manifest rejected\n");
        return false;
    }

    if(bman.size != IMG4_DIGEST_SIZE || bman.kbag_count != 0)
    {
        printf("[eBoot] Invalid OTA manifest authorization\n");
        return false;
    }

    /*
     * pin subsequent update images to the authenticated
     * UpdateManifest rather than the installed BootManifest.
     */
    memcpy(img4_this_device.im4m_digest, bman.im4m_digest, IMG4_DIGEST_SIZE);
    if(loader_load_img4(volume, "/SoftwareUpdate/prepared/UpdateKernelCache.img4", EBOOT_LOADER_IMAGE_RESTOREKCACHE_TYPE, kernelcache, true) != IMG4_OK)
    {
        printf("[eBoot] UpdateKernelCache rejected\n");
        return false;
    }

    if(loader_load_img4(volume, "/SoftwareUpdate/prepared/UpdateRamDisk.img4", EBOOT_LOADER_IMAGE_RESTORERAMDISK_TYPE, &ramdisk, true) != IMG4_OK)
    {
        printf("[eBoot] UpdateRamDisk rejected\n");
        return false;
    }

    if(memcmp(kernelcache->im4m_digest, bman.im4m_digest, IMG4_DIGEST_SIZE) != 0 ||
       memcmp(ramdisk.im4m_digest, bman.im4m_digest, IMG4_DIGEST_SIZE) != 0)
    {
        printf("[eBoot] OTA manifest mismatch\n");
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
        printf("[eBoot] Cannot allocate UpdateRamDisk\n");
        return false;
    }

    memmove(rdsk_buf, ramdisk.data, (size_t)ramdisk.size);

    info->ramdisk_base = (uint64_t)(uintptr_t)rdsk_buf;
    info->ramdisk_size = ramdisk.size;

    memset(info->cmdline, 0, sizeof(info->cmdline));
    memcpy(einfo->install_im4m_digest, bman.data, IMG4_DIGEST_SIZE);

    einfo->im4m_flags |= EBOOT_IM4M_INSTALL;

    verbosef("[eBoot] UpdateRamDisk loaded at %p, size=%llu\n", rdsk_buf, (unsigned long long)ramdisk.size);

    return true;
}

#endif /* __eBoot__ */

void eboot_main(struct e64_boot_info *info,
                struct eboot_info *eboot_info)
{
    interrupt_init();
    interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, exception_handler);
    put_set(uart_putc);

    if(info == NULL || info->magic != E64BOOT_INFO_MAGIC)
    {
        printf("[" __target_label__ "] earlier stage gave no valid boot info\n");
        goto fail;
    }

    if(eboot_info == NULL || eboot_info->magic != EBOOT_INFO_MAGIC || eboot_info->version != EBOOT_INFO_VERSION)
    {
        printf("[" __target_label__ "] earlier stage gave no valid eboot info\n");
        goto fail;
    }

    /* finding ECID for crypto verification */
    img4_this_device.chip = platform_get_cpid();
    img4_this_device.ecid = platform_get_ecid();
    if(img4_this_device.ecid == 0)
    {
        printf("[" __target_label__ "] ECID is null which is illegal\n");
        goto fail;
    }

    memcpy(img4_this_device.nonce_hash, eboot_info->img4_nonce_hash, IMG4_NONCE_HASH_SIZE);
    memcpy(img4_this_device.im4m_digest, eboot_info->im4m_digest, IMG4_DIGEST_SIZE);

    verbose_set(eboot_info->verbose);
    bool success = gui_init_with_header(info);
    if(success)
    {
        put2_set(gui_putc);
    }
    put_banner();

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
        printf("[" __target_label__ "] invalid memory layout\n");
        goto fail;
    }

    malloc_init((uintptr_t)heap_start, (size_t)(ram_end - heap_start));

#if __eBoot__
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

    verbosef("[" __target_label__ "] loading img4 payloads\n");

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
            printf("[eBoot] Cannot open Data volume\n");
            goto fail;
        }

        if(!ota_load_images(&data_volume, info, eboot_info, &kernelcache_image))
        {
            printf("[eBoot] OTA boot failed\n");
            goto fail;
        }
    }
    else
    {
        if(loader_load_img4(&boot_volume, EBOOT_LOADER_IMAGE_KCACHE_PATH, EBOOT_LOADER_IMAGE_KCACHE_TYPE, &kernelcache_image, true) != IMG4_OK)
        {
            goto fail;
        }
    }

    /* acting upon loaded images */
    verbosef("[" __target_label__ "] setting up img4 payloads\n");
    if(success)
    {
        verbosef("[" __target_label__ "] showing logo\n");
        const char *why = gui_draw_logo(logo_image.data, logo_image.size);
        if(why != 0)
        {
            printf("[" __target_label__ "] failed to show logo: '%s'\n", why);
            goto fail;
        }
    }

    verbosef("[" __target_label__ "] relocating kernelcache\n");

    size_t arena_cap = malloc_max_aligned(EMEX64_PAGE_SIZE);
    void *kernel_arena = memalign(EMEX64_PAGE_SIZE, arena_cap);
    if(kernel_arena == NULL)
    {
        printf("[" __target_label__ "] out of memory for kernelcache\n");
        goto fail;
    }

    uint64_t kernel_load_start = (uint64_t)(uintptr_t)kernel_arena;
    uint64_t kernel_cursor = kernel_load_start;
    uint64_t kernel_limit = kernel_load_start + arena_cap;

    elf_image_t kernel_img;
    const char *missing_sym = 0;
    const char *reloc_err = elfreloc_load_ex(kernelcache_image.data, kernelcache_image.size, &kernel_cursor, kernel_limit, &symtab, &kernel_img, &missing_sym);
    if(reloc_err != 0)
    {
        printf("[" __target_label__ "] failed to relocate kernelcache: %s (%s)\n", reloc_err, missing_sym ? missing_sym : "none");
        goto fail;
    }

    size_t used = (size_t)(kernel_cursor - kernel_load_start);
    void *ptr = realloc(kernel_arena, used > 0 ? used : EMEX64_PAGE_SIZE);
    if(ptr == NULL)
    {
        free(kernel_arena);
        printf("[" __target_label__ "] failed to reallocate kernel arena\n");
        goto fail;
    }
    if(ptr != kernel_arena)
    {
        free(ptr);
        printf("[" __target_label__ "] kernel arena relocated unexpectedly\n");
        goto fail;
    }

    elf_symtab_add_image(&symtab, &kernel_img);

    info->image_start = kernel_img.base;
    info->image_end = kernel_img.base + kernel_img.span;

    verbosef("[" __target_label__ "] jumping to kernelcache entry\n");
    img4_handoff(eboot_info, &kernelcache_image, ota_mode);
    fw_jump(kernel_img.entry, info, eboot_info);

#elif __eBEC__
    /* reserve half of free DRAM for USB uploads so ramdisk + kernel fit alongside it */
    size_t upload_capacity = (malloc_max_aligned(EMEX64_PAGE_SIZE) / 2) & ~(size_t)(EMEX64_PAGE_SIZE - 1);
    void *upload_buf = memalign(EMEX64_PAGE_SIZE, upload_capacity);
    if(upload_buf == NULL)
    {
        printf("[" __target_label__ "] out of memory for recovery upload buffer\n");
        goto fail;
    }

    struct recovery_context ctx = {
        .info = info,
        .einfo = eboot_info,
        .symtab = &symtab,
        .upload_buf = upload_buf,
    };

    verbosef("[" __target_label__ "] upload buffer: %p (capacity=%llu)\n", upload_buf, (unsigned long long)upload_capacity);

    /* zero out cmdline before doing anything */
    memset(info->cmdline, 0, sizeof(info->cmdline));

    udc_recovery_run((uintptr_t)upload_buf, upload_capacity, recovery_command, &ctx);
#endif /* __eBoot__ */

fail:
    for(;;)
    {
        __asm__ __volatile__("hlt");
    }
}

#elif __LLB__ || __eBSS__

#ifndef EMEX64_MC_REG_DRAM_BASE
#define EMEX64_MC_REG_DRAM_BASE     (EMEX64_MC_BASE + 0x20)
#define EMEX64_MC_REG_DRAM_CTRL     (EMEX64_MC_BASE + 0x28)
#define EMEX64_MC_REG_DRAM_STATUS   (EMEX64_MC_BASE + 0x30)
#define EMEX64_MC_REG_DRAM_TIMING   (EMEX64_MC_BASE + 0x38)
#define EMEX64_MC_REG_DRAM_PATTERN  (EMEX64_MC_BASE + 0x40)
#define EMEX64_MC_REG_DRAM_EYE      (EMEX64_MC_BASE + 0x48)
#define EMEX64_MC_REG_DRAM_LOCK     (EMEX64_MC_BASE + 0x50)
#endif

#define MC_CTRL_PWR_EN              (1ULL << 0)
#define MC_CTRL_PLL_EN              (1ULL << 1)
#define MC_CTRL_ZQ_CAL              (1ULL << 2)
#define MC_CTRL_EYE_TRAIN           (1ULL << 3)
#define MC_CTRL_DRAM_EN             (1ULL << 4)

#define MC_STAT_PWR_OK              (1ULL << 0)
#define MC_STAT_PLL_LOCKED          (1ULL << 1)
#define MC_STAT_ZQ_DONE             (1ULL << 2)
#define MC_STAT_TRAIN_DONE          (1ULL << 3)
#define MC_STAT_READY               (1ULL << 4)
#define MC_ERR_MASK                 (0xFFULL << 8)

#define MC_TIMING_PACK(tcl, trcd, trp, tras) \
    ((uint64_t)(tcl) | ((uint64_t)(trcd) << 8) | ((uint64_t)(trp) << 16) | ((uint64_t)(tras) << 24))

static int dram_init(uint64_t *base_out,
                     uint64_t *size_out,
                     uint64_t *eye_out)
{
    uint64_t base = mmio_read64(EMEX64_MC_REG_DRAM_BASE);
    uint64_t size = mmio_read64(EMEX64_MC_REG_SIZE);
    uint64_t ctrl = 0;

    if(size == 0)
    {
        return -1;
    }

    ctrl |= MC_CTRL_PWR_EN;
    mmio_write64(EMEX64_MC_REG_DRAM_CTRL, ctrl);
    while(!(mmio_read64(EMEX64_MC_REG_DRAM_STATUS) & MC_STAT_PWR_OK)) {}

    ctrl |= MC_CTRL_PLL_EN;
    mmio_write64(EMEX64_MC_REG_DRAM_CTRL, ctrl);
    while(!(mmio_read64(EMEX64_MC_REG_DRAM_STATUS) & MC_STAT_PLL_LOCKED)) {}

    ctrl |= MC_CTRL_ZQ_CAL;
    mmio_write64(EMEX64_MC_REG_DRAM_CTRL, ctrl);
    while(!(mmio_read64(EMEX64_MC_REG_DRAM_STATUS) & MC_STAT_ZQ_DONE)) {}

    const uint64_t pattern = 0x55AA33CC0F0FF0F0ULL;
    mmio_write64(EMEX64_MC_REG_DRAM_TIMING, MC_TIMING_PACK(14, 14, 14, 32));
    mmio_write64(EMEX64_MC_REG_DRAM_PATTERN, pattern);

    ctrl |= MC_CTRL_EYE_TRAIN;
    mmio_write64(EMEX64_MC_REG_DRAM_CTRL, ctrl);

    uint64_t st;
    do
    {
        st = mmio_read64(EMEX64_MC_REG_DRAM_STATUS);
        if(st & MC_ERR_MASK)
        {
            return -2;
        }
    } while(!(st & MC_STAT_TRAIN_DONE));

    uint64_t eye = mmio_read64(EMEX64_MC_REG_DRAM_EYE);
    uint32_t expected_sig = (uint32_t)((pattern ^ (pattern >> 32)) * 0x9E3779B1U);
    if((uint32_t)eye != expected_sig)
    {
        return -3;
    }

    ctrl |= MC_CTRL_DRAM_EN;
    mmio_write64(EMEX64_MC_REG_DRAM_CTRL, ctrl);
    while(!(mmio_read64(EMEX64_MC_REG_DRAM_STATUS) & MC_STAT_READY)) {}
    mmio_write64(EMEX64_MC_REG_DRAM_LOCK, 1);

    volatile uint64_t *dram = (volatile uint64_t *)base;
    for(uint32_t bit = 0; bit < 64; bit++)
    {
        uint64_t pat = 1ULL << bit;
        dram[0] = pat;
        dram[1] = ~pat;
        if(dram[0] != pat || dram[1] != ~pat)
        {
            return -4;
        }
    }
    dram[0] = 0;
    dram[1] = 0;

    *base_out = base;
    *size_out = size;
    *eye_out = eye;
    return 0;
}

void llb_main(struct e64_boot_info *info, struct eboot_info *eboot_info) __asm__("eboot_main");
void llb_main(struct e64_boot_info *info,
              struct eboot_info *eboot_info)
{
    interrupt_init();
    interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, exception_handler);
    put_set(uart_putc);

    if(info == NULL || info->magic != E64BOOT_INFO_MAGIC)
    {
        printf("[" __target_label__ "] earlier stage gave no valid boot info\n");
        goto fail;
    }

    if(eboot_info == NULL || eboot_info->magic != EBOOT_INFO_MAGIC || eboot_info->version != EBOOT_INFO_VERSION)
    {
        printf("[" __target_label__ "] earlier stage gave no valid eboot info\n");
        goto fail;
    }

    /* finding ECID for crypto verification */
    img4_this_device.chip = platform_get_cpid();
    img4_this_device.ecid = platform_get_ecid();
    if(img4_this_device.ecid == 0)
    {
        printf("[" __target_label__ "] ECID is null which is illegal\n");
        goto fail;
    }

    memcpy(img4_this_device.nonce_hash, eboot_info->img4_nonce_hash, IMG4_NONCE_HASH_SIZE);
    memcpy(img4_this_device.im4m_digest, eboot_info->im4m_digest, IMG4_DIGEST_SIZE);

    uint64_t dram_base = 0;
    uint64_t dram_size = 0;
    uint64_t dram_eye = 0;
    int dram_rc = dram_init(&dram_base, &dram_size, &dram_eye);
    if(dram_rc != 0)
    {
        printf("[" __target_label__ "] DRAM training failed (%d, status=0x%llx)\n", dram_rc, (unsigned long long)mmio_read64(EMEX64_MC_REG_DRAM_STATUS));
        goto fail;
    }

    /* hello framebuffer basically */
    bool gui_is_up = gui_init();
    if(gui_is_up)
    {
        put2_set(gui_putc);
    }

    verbose_set(eboot_info->verbose);
    put_banner();
    verbosef("[" __target_label__ "] DRAM trained (base=0x%llx size=%llu MiB eye=0x%llx)\n", (unsigned long long)dram_base, (unsigned long long)(dram_size >> 20), (unsigned long long)dram_eye);

    /* for the eBoot stage */
    struct img4_image eboot_image;
    const char *eboot_name =
#if __LLB__
    "eBoot"
#elif __eBSS__
    "eBEC"
#endif /* __LLB__ */
    ;

    uint64_t heap_end = fw_ram_end();
    if(gui_fb > dram_base && gui_fb < heap_end)
    {
        heap_end = gui_fb;
    }
    if(heap_end <= dram_base)
    {
        printf("[" __target_label__ "] invalid DRAM heap layout\n");
        goto fail;
    }
    malloc_init(dram_base, heap_end - dram_base);

#if __LLB__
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

    verbosef("[" __target_label__ "] loading eBoot img4 payload\n");

    if(loader_load_img4(&boot_volume, EBOOT_LOADER_IMAGE_EBOOT_PATH, EBOOT_LOADER_IMAGE_EBOOT_TYPE, &eboot_image, true) != IMG4_OK)
    {
        goto fail;
    }

#elif __eBSS__
    verbosef("[" __target_label__ "] going back into download mode\n");

    /* DFU download mode */
    size_t dfu_max = malloc_max_aligned(EMEX64_PAGE_SIZE);
    void *dfu_buf = memalign(EMEX64_PAGE_SIZE, dfu_max);
    if(dfu_buf == NULL)
    {
        printf("[" __target_label__ "] out of memory for DFU download buffer\n");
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
            printf("[" __target_label__ "] DFU eBEC signature invalid: %s\n", img4_error(err));
            continue;
        }

        verbosef("[" __target_label__ "] loaded eBEC (codesignature valid) at %p - %p\n", dfu_buf, (void *)((uint8_t *)dfu_buf + eboot_image.size));

        break;
    }
#endif /* __LLB__ */

    /* relocating eBoot to DRAM base */
    verbosef("[" __target_label__ "] moving %s to %p - %p\n", eboot_name, dram_base, (void *)((uint8_t *)dram_base + eboot_image.size));
    memmove((void *)dram_base, eboot_image.data, eboot_image.size);

    /* repopulate the boot info */
    info->memory_size = dram_size;
    info->image_start = dram_base;
    info->firmware_end = (uint64_t)__bss_end;
    info->image_end = dram_base + eboot_image.size;
    if(gui_fb)
    {
        info->screen_y = (uint64_t)(gui.line + (gui.column != 0)) * GUI_LINE_HEIGHT + GUI_MARGIN;
        info->fb_base = gui_fb;
        info->fb_width = gui_width;
        info->fb_height = gui_height;
        info->fb_stride = gui_width;
        info->fb_format = 1;
        info->gpu_regs = display_bar;
    }

    verbosef("[" __target_label__ "] jumping to %s entry (0x%lx)\n", eboot_name, dram_base);

    /* boot's into next stage hopefully */
    fw_jump(dram_base, info, eboot_info);

fail:
    for(;;)
    {
        __asm__ __volatile__("hlt");
    }
}

#elif __SecureROM__

#define STACK_SIZE 0x4000UL

void securerom_boot_into_next_stage(struct img4_image *next_image,
                                    struct blkdev *blk,
                                    uint8_t partition)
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

    printf("[" __target_label__ "] jumping to eBSS entry (0x%lx)\n", exec_start);
    fw_jump(exec_start, &boot_info, &eboot_info);
}

void securerom_main(void) __asm__("eboot_main");
void securerom_main(void)
{
    interrupt_init();
    interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, exception_handler);
    put_set(uart_putc);
    verbose_set(true);  /* SecureROM shall be loud in UART */

    malloc_init((uintptr_t)__bss_end, (EMEX64_SRAM_END - STACK_SIZE) - (uintptr_t)__bss_end);

    put_banner();

    /* finding ECID for crypto verification */
    img4_this_device.chip = platform_get_cpid();
    img4_this_device.ecid = platform_get_ecid();
    if(img4_this_device.ecid == 0)
    {
        printf("[" __target_label__ "] ECID is null which is illegal\n");
        return;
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
        printf("[" __target_label__ "] ApNonce generator is 0, trying to generate\n");
        __asm__ __volatile__("rdrnd %0" : "=r"(nonce_generator));
        mmio_write64(NVRAM_BASE + NVRAM_REG_AP_NONCE_GENERATOR, nonce_generator);

        nonce_generator = mmio_read64(NVRAM_BASE + NVRAM_REG_AP_NONCE_GENERATOR);
        if(nonce_generator == 0)
        {
            printf("[" __target_label__ "] ApNonce generator is still 0 which is illegal\n");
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
    uint64_t blkc = blk_count();
    for(uint64_t i = 0; i < blkc; i++)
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
        for(uint32_t i = 0; i < BLK_MAX_PARTITIONS && d->target.partitions[i].sectors > 0; i++)
        {
            /* we gotta get the LLB (LowLevelBootloader) */
            struct universal_fs_volume boot_volume;
            struct img4_image llb_image;
            if(!loader_open_volume(&disk, d->target.partitions[i].lba, &boot_volume) ||
               loader_load_img4(&boot_volume, EBOOT_LOADER_IMAGE_LLB_PATH, EBOOT_LOADER_IMAGE_LLB_TYPE, &llb_image, false) != IMG4_OK)
            {
                continue;
            }

            /* booting into LLB */
            securerom_boot_into_next_stage(&llb_image, d, i);
        }
    }

    /* ouweeeeee */
    printf("[" __target_label__ "] no bootable disk found, fallback into DFU download mode\n");

    /* initializing DFU personalization =3 */
    if(nvram_generate_nonce())
    {
        printf("[" __target_label__ "] ApNonce generation failed\n");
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
        printf("[" __target_label__ "] out of memory for DFU download buffer\n");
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
            printf("[" __target_label__ "] DFU eBSS signature invalid: %s\n", img4_error(err));
            continue;
        }

        verbosef("[" __target_label__ "] loaded eBSS (codesignature valid) at %p - %p\n", dfu_buf, (void *)((uint8_t *)dfu_buf + dfu_size));

        /* booting into eBSS */
        securerom_boot_into_next_stage(&ebss_image, NULL, 0);
    }
}

#endif /* !__SecureROM__ */
