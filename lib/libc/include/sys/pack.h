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

#ifndef __SYS_PACK_H
#define __SYS_PACK_H

#include <stdint.h>
#include <stdbool.h>

/* taken from EmexToolchain */
#define P7(a) ((uint64_t)((a) & 0x7F))
#define PACK1(a) P7(a)
#define PACK2(a,b) (PACK1(a) | (P7(b) << 7))
#define PACK3(a,b,c) (PACK2(a,b) | (P7(c) << 14))
#define PACK4(a,b,c,d) (PACK3(a,b,c) | (P7(d) << 21))
#define PACK5(a,b,c,d,e) (PACK4(a,b,c,d) | (P7(e) << 28))
#define PACK6(a,b,c,d,e,f) (PACK5(a,b,c,d,e) | (P7(f) << 35))
#define PACK7(a,b,c,d,e,f,g) (PACK6(a,b,c,d,e,f) | (P7(g) << 42))
#define PACK8(a,b,c,d,e,f,g,h) (PACK7(a,b,c,d,e,f,g) | (P7(h) << 49))
#define PACK9(a,b,c,d,e,f,g,h,i) (PACK8(a,b,c,d,e,f,g,h) | (P7(i) << 56))

#define PACK_CAT_(a,b) a##b
#define PACK_CAT(a,b)  PACK_CAT_(a,b)
#define PACK_NARG(...) PACK_NARG_(__VA_ARGS__, e,e,e,e,e,e,e,e,e,e,e,e,e,e,e,e,e,e,e,e,e,e,e, 9,8,7,6,5,4,3,2,1,0)
#define PACK_NARG_( _1,_2,_3,_4,_5,_6,_7,_8,_9,_10,_11,_12,_13,_14,_15,_16, _17,_18,_19,_20,_21,_22,_23,_24,_25,_26,_27,_28,_29,_30,_31,_32, N, ...) N
#define PACKe(...) ((uint64_t)0 * sizeof(struct { static_assert(0, "PACK: name has more than 9 characters"); char _c; }))
#define PACK(...) PACK_CAT(PACK, PACK_NARG(__VA_ARGS__))(__VA_ARGS__)

static inline uint64_t pack_name(const char *s)
{
    if(s == NULL)
    {
        return UINT64_MAX;
    }

    uint64_t v = 0;
    int32_t i = 0;
    for(; i < 9 && s[i]; i++)
    {
        v |= (uint64_t)(s[i] & 0x7F) << (i * 7);
    }
    return s[i] ? UINT64_MAX : v;
}

static inline uint64_t pack_name_n(const char *s,
                                   int32_t len)
{
    if(s == NULL || len > 9)
    {
        return UINT64_MAX;
    }

    uint64_t v = 0;
    int32_t i = 0;
    for(; i < len; i++)
    {
        v |= (uint64_t)(s[i] & 0x7F) << (i * 7);
    }
    return v;
}

static inline uint64_t pack_name_until(const char *s,
                                       char delimiter)
{
    if(s == NULL)
    {
        return UINT64_MAX;
    }

    uint64_t v = 0;
    int32_t i = 0;
    for(; i < 9 && s[i] && s[i] != delimiter; i++)
    {
        v |= (uint64_t)(s[i] & 0x7F) << (i * 7);
    }
    return (i == 9 && s[i] && s[i] != delimiter) ? UINT64_MAX : v;
}

static inline int32_t get_packed_len(uint64_t packed)
{
    if(packed == UINT64_MAX)
    {
        return 0;
    }
    
    int32_t len = 0;
    for(int32_t i = 0; i < 9; i++)
    {
        if((packed >> (i * 7)) & 0x7F)
        {
            len = i + 1;
        }
    }
    return len;
}

static inline bool has_packed_prefix(uint64_t packed_name,
                                     uint64_t search_for)
{
    if(packed_name == UINT64_MAX || search_for == UINT64_MAX)
    {
        return false;
    }
    if(search_for == 0)
    {
        return true;
    }

    int32_t search_len = get_packed_len(search_for);
    int32_t bits = search_len * 7;
    uint64_t mask = ((uint64_t)1 << bits) - 1;
    return (packed_name & mask) == search_for;
}

static inline bool has_packed_suffix(uint64_t packed_name,
                                     uint64_t search_for)
{
    if(packed_name == UINT64_MAX || search_for == UINT64_MAX)
    {
        return false;
    }
    if(search_for == 0)
    {
        return true;
    }

    int32_t name_len = get_packed_len(packed_name);
    int32_t search_len = get_packed_len(search_for);

    if(search_len > name_len)
    {
        return false;
    }

    int32_t shift_bits = (name_len - search_len) * 7;
    uint64_t shifted_name = packed_name >> shift_bits;

    return shifted_name == search_for;
}

static inline int32_t unpack_name(uint64_t packed,
                                  char *out,
                                  int32_t out_size)
{
    if(out == NULL || out_size <= 0)
    {
        return -1;
    }

    out[0] = '\0';

    if(packed == UINT64_MAX)
    {
        return -1;
    }

    int32_t i = 0;
    for(; i < 9; i++)
    {
        char c = (char)((packed >> (i * 7)) & 0x7F);
        if(c == '\0')
        {
            break;
        }
        if(i >= out_size - 1)
        {
            out[0] = '\0';
            return -1;
        }
        out[i] = c;
    }

    out[i] = '\0';
    return i;
}

#endif /* __SYS_PACK_H */
