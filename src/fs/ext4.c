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

#include <fs/ext4.h>
#include <stdlib.h>

#define SECTOR 512u
#define MAX_BLOCK 4096u
#define EXTENTS 0x80000u
#define TYPE_MASK 0xf000u
#define DIRECTORY 0x4000u
#define REGULAR 0x8000u

static uint8_t scratch[MAX_BLOCK] __attribute__((aligned(16)));
static uint8_t data[MAX_BLOCK] __attribute__((aligned(16)));
static uint8_t meta[MAX_BLOCK] __attribute__((aligned(16)));

struct inode {
    uint64_t size;
    uint32_t flags;
    uint16_t mode;
    uint8_t map[60];
};

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << (uint16_t)8));
}

static uint32_t rd32(const uint8_t *p)
{
    return rd16(p) | ((uint32_t)rd16(p + 2) << 16);
}

static uint64_t rd64(const uint8_t *p)
{
    return rd32(p) | ((uint64_t)rd32(p + 4) << 32);
}

static void copy(void *dst, const void *src, size_t n)
{
    uint8_t *d = dst;
    const uint8_t *s = src;
    while(n--) *d++ = *s++;
}
static void zero(void *dst, size_t n) {
    uint8_t *d = dst;
    while(n--) *d++ = 0;
}

static int equal(const void *a, const void *b, size_t n)
{
    const uint8_t *p = a, *q = b;
    while(n--) if(*p++ != *q++) return 0;
    return 1;
}

static int block_read(const struct ext4_volume *v, uint64_t b, void *out)
{
    if(b >= v->blocks || b > (UINT64_MAX - v->start - (v->scale - 1)) / v->scale)
    {
        return EXT4_ERR_CORRUPT;
    }
    return v->read(v->context, v->start + b * v->scale, v->scale, out) ? EXT4_ERR_IO : EXT4_OK;
}

static int mount_limit(struct ext4_volume *out,
                       ext4_read_fn read,
                       void *ctx,
                       uint64_t start,
                       uint64_t sectors)
{
    struct ext4_volume v = {0};
    uint32_t log, ro, rev;
    if(!out || !read || start > UINT64_MAX - 3 || sectors < 4)
    {
        return EXT4_ERR_NO_VOLUME;
    }
    if(read(ctx, start + 2, 2, scratch))
    {
        return EXT4_ERR_IO;
    }
    if(rd16(scratch + 56) != 0xef53)
    {
        return EXT4_ERR_NO_VOLUME;
    }
    log = rd32(scratch + 24);
    rev = rd32(scratch + 76);
    v.incompat = rd32(scratch + 96);
    ro = rd32(scratch + 100);
    if(log > 2 || rev > 1 || (v.incompat & ~0x22c2u) || (ro & ~0x147fu))
    {
        return EXT4_ERR_UNSUPPORTED;
    }
    if(!(rd16(scratch + 58) & 1) || (rd16(scratch + 58) & 2))
    {
        return EXT4_ERR_UNSUPPORTED;
    }
    v.read = read; v.context = ctx; v.start = start;
    v.block_size = 1024u << log; v.scale = v.block_size / SECTOR;
    v.blocks = rd32(scratch + 4);
    if(v.incompat & 0x80) v.blocks |= (uint64_t)rd32(scratch + 336) << 32;
    v.first_data_block = rd32(scratch + 20);
    v.blocks_per_group = rd32(scratch + 32);
    v.inodes = rd32(scratch);
    v.inodes_per_group = rd32(scratch + 40);
    v.inode_size = rev ? rd16(scratch + 88) : 128;
    v.desc_size = (v.incompat & 0x80) ? rd16(scratch + 254) : 32;
    if(v.first_data_block != (log == 0) || v.blocks <= v.first_data_block ||
       v.blocks > sectors / v.scale || v.blocks > (UINT64_MAX - start) / v.scale ||
       !v.blocks_per_group || v.blocks_per_group > v.block_size * 8 ||
       !v.inodes_per_group || v.inodes_per_group > v.block_size * 8 || v.inodes < 2 ||
       v.inode_size < 128 || v.inode_size > v.block_size ||
       (v.inode_size & (v.inode_size - 1)) ||
       v.desc_size < ((v.incompat & 0x80) ? 64u : 32u) ||
       v.desc_size > v.block_size || v.block_size % v.desc_size)
    {
        return EXT4_ERR_CORRUPT;
    }
    v.groups = (v.blocks - v.first_data_block - 1) / v.blocks_per_group + 1;
    if((v.inodes - 1) / v.inodes_per_group >= v.groups)
    {
        return EXT4_ERR_CORRUPT;
    }
    *out = v;
    return EXT4_OK;
}

int ext4_mount_at(struct ext4_volume *v,
                  ext4_read_fn read,
                  void *ctx,
                  uint64_t start)
{
    return mount_limit(v, read, ctx, start, UINT64_MAX - start);
}

int ext4_mount(struct ext4_volume *v,
               ext4_read_fn read,
               void *ctx)
{
    static const uint8_t linux_guid[16] = {0xaf,0x3d,0xc6,0x0f,0x83,0x84,0x72,0x47,0x8e,0x79,0x3d,0x69,0xd8,0x47,0x7d,0xe4};
    uint8_t sector[512];
    int err = ext4_mount_at(v, read, ctx, 0), last = err;
    if(err == EXT4_OK)
    {
        return err;
    }
    if(!read)
    {
        return err;
    }
    if(!read(ctx, 1, 1, sector) && equal(sector, "EFI PART", 8))
    {
        uint64_t base = rd64(sector + 72);
        uint32_t n = rd32(sector + 80), sz = rd32(sector + 84);
        if(sz < 128 || sz > 512 || 512 % sz || n > 1024 || !base || base > UINT64_MAX - 1024)
        {
            return EXT4_ERR_CORRUPT;
        }
        for(uint32_t i = 0; i < n; i++)
        {
            uint32_t off = i * sz % 512;
            if(!off && read(ctx, base + i * sz / 512, 1, sector)) return EXT4_ERR_IO;
            if(equal(sector + off, linux_guid, 16))
            {
                uint64_t first = rd64(sector + off + 32), end = rd64(sector + off + 40);
                if(!first || end < first || end == UINT64_MAX)
                {
                    return EXT4_ERR_CORRUPT;
                }
                err = mount_limit(v, read, ctx, first, end - first + 1);
                if(!err)
                {
                    return err;
                }
                if(err != EXT4_ERR_NO_VOLUME)
                {
                    last = err;
                }
            }
        }
        return last;
    }
    if(read(ctx, 0, 1, sector))
    {
        return EXT4_ERR_IO;
    }
    if(rd16(sector + 510) == 0xaa55)
    {
        for(unsigned i = 0; i < 4; i++)
        {
            const uint8_t *p = sector + 446 + i * 16;
            if(p[4] == 0x83 && rd32(p + 8))
            {
                err = mount_limit(v, read, ctx, rd32(p + 8), rd32(p + 12));
                if(!err)
                {
                    return err;
                }
                if(err != EXT4_ERR_NO_VOLUME)
                {
                    last = err;
                }
            }
        }
    }
    return last;
}

static int inode_read(const struct ext4_volume *v,
                      uint32_t ino,
                      struct inode *out)
{
    uint64_t group, table, offset, b;
    uint32_t per = v->block_size / v->desc_size;
    const uint8_t *p;
    int err;
    if(!ino || ino > v->inodes)
    {
        return EXT4_ERR_CORRUPT;
    }
    group = (ino - 1) / v->inodes_per_group;
    b = v->first_data_block + 1 + group / per;
    if((err = block_read(v, b, meta)))
    {
        return err;
    }
    p = meta + (group % per) * v->desc_size;
    table = rd32(p + 8);
    if(v->incompat & 0x80) table |= (uint64_t)rd32(p + 40) << 32;
    offset = (uint64_t)((ino - 1) % v->inodes_per_group) * v->inode_size;
    if(!table || table >= v->blocks || offset / v->block_size >= v->blocks - table)
    {
        return EXT4_ERR_CORRUPT;
    }
    if((err = block_read(v, table + offset / v->block_size, meta)))
    {
        return err;
    }
    p = meta + offset % v->block_size;
    out->mode = rd16(p); out->size = rd32(p + 4); out->flags = rd32(p + 32);
    if((out->mode & TYPE_MASK) == REGULAR || (out->mode & TYPE_MASK) == DIRECTORY)
    {
        out->size |= (uint64_t)rd32(p + 108) << 32;
    }
    if(out->flags & (0x4u | 0x800u | 0x100000u | 0x10000000u | 0x40000000u))
    {
        return EXT4_ERR_UNSUPPORTED;
    }
    copy(out->map, p + 40, 60);
    if(!rd16(p + 26))
    {
        return EXT4_ERR_CORRUPT;
    }
    return EXT4_OK;
}

static int extent_map(const struct ext4_volume *v,
                      const struct inode *in,
                      uint32_t logical,
                      uint64_t *physical)
{
    const uint8_t *p = in->map;
    uint32_t bytes = 60;
    unsigned expected = rd16(p + 6);
    if(expected > 5)
    {
        return EXT4_ERR_CORRUPT;
    }
    *physical = 0;
    for(;;)
    {
        unsigned n = rd16(p + 2), max = rd16(p + 4), depth = rd16(p + 6);
        const uint8_t *chosen = NULL;
        uint32_t prev = 0;
        uint64_t prev_end = 0;
        if(rd16(p) != 0xf30a || depth != expected || max > (bytes - 12) / 12 || n > max || (depth && !n))
        {
            return EXT4_ERR_CORRUPT;
        }
        for(unsigned i = 0; i < n; i++)
        {
            const uint8_t *e = p + 12 + i * 12;
            uint32_t first = rd32(e);
            if(i && first <= prev) return EXT4_ERR_CORRUPT;
            prev = first;
            if(!depth)
            {
                uint32_t raw = rd16(e + 4), len = raw > 32768 ? raw - 32768 : raw;
                uint64_t b = rd32(e + 8) | ((uint64_t)rd16(e + 6) << 32);
                if(!len || first < prev_end || !b || b >= v->blocks || len > v->blocks - b || (uint64_t)first + len > (UINT64_C(1) << 32))
                {
                    return EXT4_ERR_CORRUPT;
                }
                prev_end = (uint64_t)first + len;
                if(logical >= first && (uint64_t)logical < prev_end && raw <= 32768)
                {
                    *physical = b + logical - first;
                }
            }
            else if(first <= logical)
            {
                chosen = e;
            }
        }
        if(!depth || !chosen)
        {
            return EXT4_OK;
        }
        uint64_t b = rd32(chosen + 4) | ((uint64_t)rd16(chosen + 8) << 32);
        if(!b)
        {
            return EXT4_ERR_CORRUPT;
        }
        int err = block_read(v, b, meta);
        if(err)
        {
            return err;
        }
        p = meta; bytes = v->block_size; expected--;
    }
}

static int map_block(const struct ext4_volume *v,
                     const struct inode *in,
                     uint64_t logical,
                     uint64_t *physical)
{
    uint64_t n = v->block_size / 4, span = n;
    unsigned level;
    if(logical > UINT32_MAX)
    {
        return EXT4_ERR_TOO_LARGE;
    }
    if(in->flags & EXTENTS)
    {
        return extent_map(v, in, (uint32_t)logical, physical);
    }
    if(logical < 12)
    {
        *physical = rd32(in->map + logical * 4);
        return EXT4_OK;
    }
    logical -= 12;
    for(level = 1; level <= 3; level++, span *= n)
    {
        if(logical < span)
        {
            break;
        }
        logical -= span;
    }
    if(level > 3)
    {
        return EXT4_ERR_TOO_LARGE;
    }
    *physical = rd32(in->map + (11 + level) * 4);
    while(level-- && *physical)
    {
        int err = block_read(v, *physical, meta);
        if(err)
        {
            return err;
        }
        span /= n;
        *physical = rd32(meta + (logical / span) * 4);
        logical %= span;
    }
    return EXT4_OK;
}
static int file_block(const struct ext4_volume *v,
                      const struct inode *in,
                      uint64_t logical,
                      void *out)
{
    uint64_t b;
    int err = map_block(v, in, logical, &b);
    if(err)
    {
        return err;
    }
    if(!b)
    {
        zero(out, v->block_size);
        return EXT4_OK;
    }
    return block_read(v, b, out);
}
static int dir_find(const struct ext4_volume *v,
                    const struct inode *dir,
                    const char *name,
                    size_t len,
                    uint32_t *ino)
{
    if(!dir->size || dir->size % v->block_size || dir->size > UINT64_C(0x100000000))
    {
        return EXT4_ERR_CORRUPT;
    }
    for(uint64_t b = 0; b < dir->size / v->block_size; b++)
    {
        int err = file_block(v, dir, b, data);
        if(err)
        {
            return err;
        }
        for(uint32_t off = 0; off < v->block_size;)
        {
            const uint8_t *p = data + off;
            uint32_t entry, rec, namelen;
            if(v->block_size - off < 8)
            {
                return EXT4_ERR_CORRUPT;
            }
            entry = rd32(p); rec = rd16(p + 4);
            namelen = v->incompat & 2 ? p[6] : rd16(p + 6);
            if(rec < 8 || rec % 4 || rec > v->block_size - off || namelen > rec - 8 || namelen > 255)
            {
                return EXT4_ERR_CORRUPT;
            }
            if(entry && entry > v->inodes)
            {
                return EXT4_ERR_CORRUPT;
            }
            if(entry && namelen == len && equal(p + 8, name, len))
            {
                *ino = entry; return EXT4_OK;
            }
            off += rec;
        }
    }
    return EXT4_ERR_NOT_FOUND;
}

static int path_find(const struct ext4_volume *v,
                     const char *path,
                     struct inode *in)
{
    int err;
    uint32_t ino = 2;
    if(!v || !v->read || !path)
    {
        return EXT4_ERR_NOT_FOUND;
    }
    if((err = inode_read(v, ino, in)))
    {
        return err;
    }
    while(*path)
    {
        size_t len = 0;
        while(*path == '/')
        {
            path++;
        }
        if(!*path)
        {
            break;
        }
        while(path[len] && path[len] != '/')
        {
            if(++len > 255)
            {
                return EXT4_ERR_NOT_FOUND;
            }
        }
        if((in->mode & TYPE_MASK) != DIRECTORY)
        {
            return EXT4_ERR_NOT_FOUND;
        }
        if((err = dir_find(v, in, path, len, &ino)))
        {
            return err;
        }
        if((err = inode_read(v, ino, in)))
        {
            return err;
        }
        if((in->mode & TYPE_MASK) == 0xa000)
        {
            return EXT4_ERR_UNSUPPORTED;
        }
        path += len;
    }
    return (in->mode & TYPE_MASK) == REGULAR ? EXT4_OK : EXT4_ERR_NOT_FILE;
}

int ext4_size(struct ext4_volume *v,
              const char *path,
              uint64_t *size)
{
    struct inode in;
    int err = path_find(v, path, &in);
    if(!err && size)
    {
        *size = in.size;
    }
    return err;
}

int ext4_load(struct ext4_volume *v,
              const char *path,
              void **buffer,
              uint64_t *size)
{
    struct inode in;

    if(!buffer)
    {
        return EXT4_ERR_TOO_LARGE;
    }
    *buffer = NULL;

    int err = path_find(v, path, &in);
    if(err)
    {
        return err;
    }
    if(size)
    {
        *size = in.size;
    }
    if(in.size > SIZE_MAX)
    {
        return EXT4_ERR_TOO_LARGE;
    }
    if(in.size == 0)
    {
        return EXT4_OK;
    }

    uint8_t *base = malloc((size_t)in.size);
    if(!base)
    {
        return EXT4_ERR_TOO_LARGE;
    }

    uint8_t *out = base;
    for(uint64_t left = in.size, b = 0; left; b++)
    {
        size_t n = left < v->block_size ? (size_t)left : v->block_size;
        if((err = file_block(v, &in, b, data)))
        {
            free(base);
            return err;
        }
        copy(out, data, n);
        out += n;
        left -= n;
    }

    *buffer = base;
    return EXT4_OK;
}
