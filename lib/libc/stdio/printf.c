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

#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>
#include <stddef.h>

__libc_export void __putc_always(int c);

/* it's single core anyways for now */
static bool always_enabled = false;
static bool verbose_enabled = false;

static const char *__tlabel = NULL;

void __putc(int c)
{
    if(always_enabled)
    {
        __putc_always(c);
    }
    else
    {
        putc(c);
    }
}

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
            __putc(' ');
        }
    }
    while(*s)
    {
        __putc(*s++);
    }
    for(; left && width > len; width--)
    {
        __putc(' ');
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

void vprintf(const char *fmt,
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
            __putc(*fmt);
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
                __putc('0');
                __putc('x');
                out_num((uint64_t)va_arg(ap, void *), 16, 0, width, zero, left);
                break;
            case 'c':
                __putc(va_arg(ap, int));
                break;
            case 's':
            {
                const char *s = va_arg(ap, const char *);
                out_str(s ? s : "(null)", width, left);
                break;
            }
            case 'T':
                out_str(__tlabel ? __tlabel : "(null)", width, left);
                break;
            case '%':
                __putc('%');
                break;
            default:
                __putc('%');
                __putc(*fmt);
                break;
        }
    }
}

void printf(const char *fmt,
            ...)
{
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
}

void verbosef(const char *fmt,
              ...)
{
    if(!verbose_enabled)
    {
        always_enabled = true;
    }

    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);

    always_enabled = false;
}

void verbose_set(bool enabled)
{
    verbose_enabled = enabled;
}

bool verbose_get(void)
{
    return verbose_enabled;
}

void put_tlabel_set(const char *tlabel)
{
    __tlabel = tlabel;
}

const char *put_tlabel_get(void)
{
    return __tlabel;
}
