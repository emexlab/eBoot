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

#include <nvram.h>
#include <string.h>

uint8_t nvram_checksum(const uint8_t header[NVRAM_HEADER_SIZE])
{
    unsigned sum = header[0];
    for(int i = 2; i < NVRAM_HEADER_SIZE; i++)
    {
        sum += header[i];
        sum = (sum & 0xFF) + (sum >> 8);
    }
    return (uint8_t)sum;
}

static int is_common(const uint8_t *h)
{
    static const char name[12] = NVRAM_NAME_COMMON;
    if(h[0] != NVRAM_SIG_COMMON)
    {
        return 0;
    }
    for(int i = 0; i < 12; i++)
    {
        if(h[4 + i] != (uint8_t)name[i])
        {
            return 0;
        }
    }
    return 1;
}

int nvram_common(const uint8_t *nvram,
                 size_t size,
                 size_t *offset,
                 size_t *length)
{
    size_t at = 0;

    while(size - at >= NVRAM_HEADER_SIZE)
    {
        const uint8_t *h = nvram + at;
        size_t blocks = ((size_t)h[2] << 8) | h[3];
        size_t bytes = blocks * NVRAM_HEADER_SIZE;
        if(blocks == 0 || bytes > size - at || h[1] != nvram_checksum(h))
        {
            return -1;
        }
        if(is_common(h))
        {
            *offset = at + NVRAM_HEADER_SIZE;
            *length = bytes - NVRAM_HEADER_SIZE;
            return 0;
        }
        at += bytes;
    }
    return -1;
}

int nvram_get(const uint8_t *vars,
              size_t size,
              const char *name,
              const char **value,
              size_t *value_size)
{
    size_t at = 0;

    while(at < size && vars[at] != 0)
    {
        size_t end = at;
        while(end < size && vars[end] != 0)
        {
            end++;
        }

        size_t i = 0;
        while(name[i] != 0 && at + i < end && vars[at + i] == (uint8_t)name[i])
        {
            i++;
        }
        if(name[i] == 0 && at + i < end && vars[at + i] == '=')
        {
            *value = (const char *)vars + at + i + 1;
            *value_size = end - (at + i + 1);
            return 0;
        }
        at = end + 1;
    }
    return -1;
}

#if __eBootSource__
void nvram_read_boot_args(char *out,
                          uint64_t size)
{
    const char *value;
    size_t value_size, offset, length;
    uint64_t bytes = mmio_read64(EMEX64_NVRAM_BASE + EMEX64_NVRAM_BYTES);

    out[0] = 0;
    if(bytes == 0 || bytes > EMEX64_NVRAM_BYTES)
    {
        bytes = EMEX64_NVRAM_BYTES;
    }

    static uint8_t nvram_buf[EMEX64_NVRAM_BYTES];
    for(uint64_t i = 0; i + 8 <= bytes; i += 8)
    {
        uint64_t value_cpy = mmio_read64(EMEX64_NVRAM_BASE + i);
        memcpy(nvram_buf + i, &value_cpy, sizeof(value_cpy));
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
    memcpy(out, value, value_size);
    out[value_size] = 0;
}

int nvram_ota_update_requested(void)
{
    const char *value;
    size_t value_size, offset, length;
    uint64_t bytes = mmio_read64(EMEX64_NVRAM_BASE + EMEX64_NVRAM_BYTES);
    if(bytes == 0 || bytes > EMEX64_NVRAM_BYTES)
    {
        bytes = EMEX64_NVRAM_BYTES;
    }

    static uint8_t nvram_buf[EMEX64_NVRAM_BYTES];
    for(uint64_t i = 0; i < bytes; i += 8)
    {
        uint64_t word = mmio_read64(EMEX64_NVRAM_BASE + i);
        size_t n = bytes - i < 8 ? bytes - i : 8;
        memcpy(nvram_buf + i, &word, n);
    }

    if(nvram_common(nvram_buf, bytes, &offset, &length) != 0 ||
       nvram_get(nvram_buf + offset, length, "ota-update", &value, &value_size) != 0)
    {
        return 0;
    }

    return value_size == 1 && value[0] == '1';
}

static void nvram_read_nonce_at(uint8_t nonce[EMEX64_NVRAM_NONCE_BYTES],
                                uint64_t reg)
{
    for(uint64_t i = 0; i < EMEX64_NVRAM_NONCE_BYTES; i += 8)
    {
        uint64_t value = mmio_read64(reg + i);
        for(uint64_t j = 0; j < 8; j++)
        {
            nonce[i + j] = (uint8_t)(value >> (j * 8));
        }
    }
}

void nvram_read_nonce(uint8_t nonce[EMEX64_NVRAM_NONCE_BYTES])
{
    nvram_read_nonce_at(nonce, EMEX64_NVRAM_REG_AP_NONCE);
}

void nvram_read_boot_nonce(uint8_t nonce[EMEX64_NVRAM_NONCE_BYTES])
{
    nvram_read_nonce_at(nonce, EMEX64_NVRAM_REG_BOOT_NONCE);
}

int nvram_generate_nonce(void)
{
    mmio_write64(EMEX64_NVRAM_REG_NONCE_CTRL, EMEX64_NVRAM_NONCE_GENERATE);
    return mmio_read64(EMEX64_NVRAM_REG_NONCE_CTRL) ? -1 : 0;
}

#endif /* __eBootSource__ */
