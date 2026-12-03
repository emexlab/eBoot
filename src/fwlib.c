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

#include <fw.h>
#include <config.h>
#include <EmexToolchain/Boot/e64boot.h>

static void out_str(const char *s,
                    int width,
                    int left)
{
    int len = 0;
    while(s[len])
    {
        len++;
    }
    if(!left)
    {
        for(; width > len; width--)
        {
            putc(' ');
        }
    }
    while(*s)
    {
        putc(*s++);
    }
    for(; left && width > len; width--)
    {
        putc(' ');
    }
}

static void out_num(uint64_t v,
                    unsigned base,
                    int is_signed,
                    int width,
                    bool zero,
                    bool left)
{
    char buf[24], tmp[26];
    int n = 0, i = 0;

    if(is_signed && (int64_t)v < 0)
    {
        tmp[i++] = '-';
        v = -v;
    }
    do
    {
        buf[n++] = "0123456789abcdef"[v % base];
        v /= base;
    } while(v);

    if(zero && !left)
    {
        while(i + n < width)
        {
            buf[n++] = '0';
        }
    }
    while(n)
    {
        tmp[i++] = buf[--n];
    }
    tmp[i] = 0;
    out_str(tmp, width, left);
}

void fw_vprintf(const char *fmt,
                va_list ap)
{
    for(; *fmt; fmt++)
    {
        int width = 0;
        bool is_long = false, is_size = false, zero = false, left = false;

        /*
         * making sure it is a "conversion specification introducer"
         * ...yes I looked that up lol... before doing any type of
         * advanced token handling.
         */
        if(*fmt != '%')
        {
            putc(*fmt);
            continue;
        }

        /* skip past the "conversion specification introducer" */
        fmt++;

        if(*fmt == '-')
        {
            left = true;
            fmt++;
        }
        if(*fmt == '0')
        {
            zero = true;
            fmt++;
        }
        while(*fmt >= '0' && *fmt <= '9')
        {
            width = width * 10 + (*fmt++ - '0');
        }
        while(*fmt == 'l' || *fmt == 'z')
        {
            if(*fmt == 'l')
            {
                is_long = true;
            }
            else
            {
                is_size = true;
            }
            fmt++;
        }

        switch(*fmt)
        {
            case 'd':
            {
                int64_t val = is_size ? (int64_t)va_arg(ap, ptrdiff_t) : is_long ? (int64_t)va_arg(ap, long) : (int64_t)va_arg(ap, int);
                out_num((uint64_t)val, 10, 1, width, zero, left);
                break;
            }
            case 'u':
            {
                uint64_t val = is_size ? va_arg(ap, size_t) : is_long ? va_arg(ap, unsigned long) : va_arg(ap, unsigned int);
                out_num(val, 10, 0, width, zero, left);
                break;
            }
            case 'x':
            {
                uint64_t val = is_size ? va_arg(ap, size_t) : is_long ? va_arg(ap, unsigned long) : va_arg(ap, unsigned int);
                out_num(val, 16, 0, width, zero, left);
                break;
            }
            case 'p':
                putc('0');
                putc('x');
                out_num((uint64_t)va_arg(ap, void *), 16, 0, width, zero, left);
                break;
            case 'c':
                putc(va_arg(ap, int));
                break;
            case 's':
            {
                const char *s = va_arg(ap, const char *);
                out_str(s ? s : "(null)", width, left);
                break;
            }
            case 'T':
                #if __SecureROM__
                out_str("SecureROM", width, left);
                #elif __LLB__
                out_str("LLB", width, left);
                #elif __eBoot__
                out_str("eBoot", width, left);
                #elif __eBSS__
                out_str("eBSS", width, left);
                 #elif __eBEC__
                out_str("eBEC", width, left);
                #else
                out_str("(null)", width, left);
                #endif /* __SecureROM__ */
                break;
            case '%':
                putc('%');
                break;
            default:
                putc('%');
                putc(*fmt);
                break;
        }
    }
}

void fw_printf(const char *fmt,
               ...)
{
    va_list ap;
    va_start(ap, fmt);
    fw_vprintf(fmt, ap);
    va_end(ap);
}

void fw_put_size(uint64_t bytes)
{
    static const char *units[] = { "B", "KiB", "MiB", "GiB", "TiB" };
    int u = 0;
    while(u < 4 && bytes >= 1024 && (bytes % 1024 == 0 || bytes >= 1024 * 10))
    {
        bytes /= 1024;
        u++;
    }
    fw_printf("%lu %s", bytes, units[u]);
}

static uint32_t crc_table[256];
static int crc_ready;

uint32_t fw_crc32_update(uint32_t crc,
                         const void *data,
                         uint64_t len)
{
    const uint8_t *p = data;

    if(!crc_ready)
    {
        for(uint32_t i = 0; i < 256; i++)
        {
            uint32_t c = i;
            for(int k = 0; k < 8; k++)
            {
                c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
            }
            crc_table[i] = c;
        }
        crc_ready = 1;
    }

    crc = ~crc;
    while(len--)
    {
        crc = crc_table[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    }

    return ~crc;
}

void fw_jump(uint64_t entry,
             void *arg)
{
    static struct e64_boot_info saved_info;

    if(arg != 0)
    {
        const uint8_t *src = (const uint8_t *)arg;
        volatile uint8_t *dst = (volatile uint8_t *)&saved_info;
        for(size_t i = 0; i < sizeof(saved_info); i++)
        {
            dst[i] = src[i];
        }
        arg = &saved_info;
    }

    register uint64_t r0 __asm__("r0") = (uint64_t)arg;
    __asm__ __volatile__("b %1" : : "r"(r0), "r"(entry) : "memory");
    __builtin_unreachable();
}
