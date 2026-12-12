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

#include <fw.h>
#include <io/blk.h>
#include <fs/universal.h>
#include <EmexToolchain/Boot/e64boot.h>
#include <stdio.h>
#include <string.h>
#include <config.h>

#define SECTOR              E64BOOT_SECTOR_SIZE
#define MAX_ENTRY_BYTES     (64 * 1024)

static const uint8_t part_type_guid[kUniversalFSTypeCount][16] = {
    [kUniversalFSTypeEXT4] = {
        0xAF, 0x3D, 0xC6, 0x0F, 0x83, 0x84, 0x72, 0x47,
        0x8E, 0x79, 0x3D, 0x69, 0xD8, 0x47, 0x7D, 0xE4,
    },
    [kUniversalFSTypeFAT] = {
        0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11,
        0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B,
    }
};

static struct blkdev *devices[BLK_MAX_DEVICES];
static int device_count;

static uint8_t sector_buf[BLK_SECTOR_SIZE];
static uint8_t entry_buf[MAX_ENTRY_BYTES];

static int read_gpt_header(struct blkdev *d,
                           uint64_t lba,
                           struct gpt_header *h)
{
    int err = d->read(d, lba, 1, sector_buf);
    if(err)
    {
        printf("[" __target_label__ ":BlockIO] %s: reading LBA %lu failed (%s)\n", d->name, lba, d->strerror(d, err));
        return -1;
    }

    memcpy(h, sector_buf, sizeof(*h));
    if((memcmp(h->signature, GPT_SIGNATURE, 8) != 0) &&
       (h->header_size < GPT_HEADER_SIZE || h->header_size > SECTOR))
    {
        return -1;
    }

    uint32_t want = h->header_crc32;
    memset(sector_buf + offsetof(struct gpt_header, header_crc32), 0, sizeof(uint32_t));
    if(fw_crc32_update(0, sector_buf, h->header_size) != want)
    {
        printf("[" __target_label__ ":BlockIO] %s: GPT header at LBA %lu has a bad checksum\n", d->name, lba);
        return -1;
    }

    if(h->entry_size < sizeof(struct gpt_entry) ||
       h->entry_count == 0 ||
       (uint64_t)h->entry_count * h->entry_size > MAX_ENTRY_BYTES)
    {
        printf("[" __target_label__ ":BlockIO] %s: unsupported GPT entry layout\n", d->name);
        return -1;
    }

    return 0;
}

static int read_gpt(struct blkdev *d,
                    struct gpt_header *h)
{
    if(read_gpt_header(d, 1, h) != 0)
    {
        if(d->sectors < 2 || read_gpt_header(d, d->sectors - 1, h) != 0)
        {
            return -1;
        }
        printf("[" __target_label__ ":BlockIO] %s: using the backup GPT\n", d->name);
    }

    uint64_t bytes = (uint64_t)h->entry_count * h->entry_size;
    uint64_t sectors = (bytes + SECTOR - 1) / SECTOR;
    int err = d->read(d, h->entries_lba, sectors, entry_buf);
    if(err)
    {
        printf("[" __target_label__ ":BlockIO] %s: reading the partition table failed (%s)\n", d->name, d->strerror(d, err));
        return -1;
    }

    if(fw_crc32_update(0, entry_buf, bytes) != h->entries_crc32)
    {
        printf("[" __target_label__ ":BlockIO] %s: partition table has a bad checksum\n", d->name);
        return -1;
    }

    return 0;
}

static void probe_boot_target(struct blkdev *d)
{
    memset(&d->target, 0, sizeof(d->target));

    /*
     * we live in modern times, igaf
     * about MBR nerds from the 90s
     * swallow my love for GPT (no
     * not the chatbot), I bet Skylo
     * is string searching for GPT
     * and found this lol, hello
     * Skylo!
     */
    struct gpt_header h;
    if(read_gpt(d, &h) != 0)
    {
        printf("[" __target_label__ ":BlockIO] %s: no valid GPT\n", d->name);
        return;
    }

    /* now lets try each partition */
    uint32_t count = 0;
    for(uint32_t i = 0; i < h.entry_count && count < BLK_MAX_PARTITIONS; i++)
    {
        struct gpt_entry entry;
        memcpy(&entry, entry_buf + (uint64_t)i * h.entry_size, sizeof(entry));
        struct gpt_entry *e = &entry;
        if(memcmp(e->type_guid, part_type_guid[kUniversalFSTypeEXT4], 16) != 0 &&
           memcmp(e->type_guid, part_type_guid[kUniversalFSTypeFAT], 16) != 0)
        {
            continue;
        }

        if(e->last_lba < e->first_lba ||
           e->last_lba >= d->sectors ||
           e->first_lba < h.first_usable_lba ||
           e->last_lba > h.last_usable_lba)
        {
            continue;
        }

        d->target.partitions[count].lba = e->first_lba;
        d->target.partitions[count].sectors = e->last_lba - e->first_lba + 1;
        count++;
    }

    if(count == 0)
    {
        return;
    }

    uint64_t bdf = 0;
    if(d->ctrl != NULL)
    {
        bdf = ((uint64_t)d->ctrl->bus << 16) | ((uint64_t)d->ctrl->dev << 8) | d->ctrl->fn;
    }

    d->target.device = ((uint64_t)d->kind << 32) | bdf;
    d->target.port = (uint64_t)d->port;
    d->target.is_target = true;
}

void blk_register(struct blkdev *b)
{
    if(b == NULL || device_count >= BLK_MAX_DEVICES)
    {
        return;
    }

    probe_boot_target(b);
    devices[device_count++] = b;
}

int blk_count(void)
{
    return device_count;
}

struct blkdev *blk_get(int index)
{
    return index >= 0 && index < device_count ? devices[index] : NULL;
}
