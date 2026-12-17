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

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <ota.h>
#include <nvram.h>
#include <libimg4pq/crypto/shake256.h>
#include <loader/loader.h>
#include <loader/image.h>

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

bool ota_open_data_volume(struct disk *disk,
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

bool ota_load_images(struct universal_fs_volume *volume,
                     struct e64_boot_info *info,
                     struct eboot_info *einfo,
                     struct img4_image *kernelcache)
{
    struct img4_image ramdisk;
    struct img4_image bman;

    verbosef("[%T] entering OTA update mode\n");

    uint8_t nonce[EMEX64_NVRAM_NONCE_BYTES];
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
