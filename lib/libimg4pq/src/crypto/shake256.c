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

#include <libimg4pq/crypto/shake256.h>
#include <string.h>

static inline uint64_t load64(const uint8_t *p)
{
    uint64_t v;
    __builtin_memcpy(&v, p, sizeof(v));
    return v;
}

#if defined(__emex64__) /* && __emex64_isa__ >= 25 FIXME: someone gotta fix this issue in EmexFoundation */

static inline void keccakf1600(uint64_t a[25])
{
    __asm__ __volatile__(
        "keccakf1600 %0"
        :
        : "r"(a)
        : "memory"
    );
}

#else

static const uint64_t round_constants[24] = {
    0x0000000000000001ULL,
    0x0000000000008082ULL,
    0x800000000000808AULL,
    0x8000000080008000ULL,
    0x000000000000808BULL,
    0x0000000080000001ULL,
    0x8000000080008081ULL,
    0x8000000000008009ULL,
    0x000000000000008AULL,
    0x0000000000000088ULL,
    0x0000000080008009ULL,
    0x000000008000000AULL,
    0x000000008000808BULL,
    0x800000000000008BULL,
    0x8000000000008089ULL,
    0x8000000000008003ULL,
    0x8000000000008002ULL,
    0x8000000000000080ULL,
    0x000000000000800AULL,
    0x800000008000000AULL,
    0x8000000080008081ULL,
    0x8000000000008080ULL,
    0x0000000080000001ULL,
    0x8000000080008008ULL
};

static inline uint64_t rol(uint64_t v,
                           unsigned n)
{
    n &= 63;
    return (v << n) | (v >> ((64 - n) & 63));
}

static void keccakf1600(uint64_t a[25])
{
    uint64_t b[25];
    uint64_t c0, c1, c2, c3, c4;
    uint64_t d0, d1, d2, d3, d4;

    for(unsigned round = 0; round < 24; round++)
    {
        /* Theta */
        c0 = a[0] ^ a[5] ^ a[10] ^ a[15] ^ a[20];
        c1 = a[1] ^ a[6] ^ a[11] ^ a[16] ^ a[21];
        c2 = a[2] ^ a[7] ^ a[12] ^ a[17] ^ a[22];
        c3 = a[3] ^ a[8] ^ a[13] ^ a[18] ^ a[23];
        c4 = a[4] ^ a[9] ^ a[14] ^ a[19] ^ a[24];

        d0 = c4 ^ rol(c1, 1);
        d1 = c0 ^ rol(c2, 1);
        d2 = c1 ^ rol(c3, 1);
        d3 = c2 ^ rol(c4, 1);
        d4 = c3 ^ rol(c0, 1);

        /* Combined Theta, Rho and Pi */
        b[0] = a[0] ^ d0;
        b[10] = rol(a[1] ^ d1, 1);
        b[20] = rol(a[2] ^ d2, 62);
        b[5] = rol(a[3] ^ d3, 28);
        b[15] = rol(a[4] ^ d4, 27);

        b[16] = rol(a[5] ^ d0, 36);
        b[1] = rol(a[6] ^ d1, 44);
        b[11] = rol(a[7] ^ d2, 6);
        b[21] = rol(a[8] ^ d3, 55);
        b[6] = rol(a[9] ^ d4, 20);

        b[7] = rol(a[10] ^ d0, 3);
        b[17] = rol(a[11] ^ d1, 10);
        b[2] = rol(a[12] ^ d2, 43);
        b[12] = rol(a[13] ^ d3, 25);
        b[22] = rol(a[14] ^ d4, 39);

        b[23] = rol(a[15] ^ d0, 41);
        b[8] = rol(a[16] ^ d1, 45);
        b[18] = rol(a[17] ^ d2, 15);
        b[3] = rol(a[18] ^ d3, 21);
        b[13] = rol(a[19] ^ d4, 8);

        b[14] = rol(a[20] ^ d0, 18);
        b[24] = rol(a[21] ^ d1, 2);
        b[9] = rol(a[22] ^ d2, 61);
        b[19] = rol(a[23] ^ d3, 56);
        b[4] = rol(a[24] ^ d4, 14);

        /* Chi */
        for(unsigned i = 0; i < 25; i += 5)
        {
            a[i + 0] = b[i + 0] ^ (~b[i + 1] & b[i + 2]);
            a[i + 1] = b[i + 1] ^ (~b[i + 2] & b[i + 3]);
            a[i + 2] = b[i + 2] ^ (~b[i + 3] & b[i + 4]);
            a[i + 3] = b[i + 3] ^ (~b[i + 4] & b[i + 0]);
            a[i + 4] = b[i + 4] ^ (~b[i + 0] & b[i + 1]);
        }

        /* Iota */
        a[0] ^= round_constants[round];
    }
}

#endif /* defined(__emex64__) && __emex64_isa__ >= 25 */

void shake256(uint8_t *out,
              size_t outlen,
              const uint8_t *in,
              size_t inlen)
{
    uint64_t state[25] = { 0 };

    while(inlen >= SHAKE256_RATE)
    {
        for(unsigned i = 0; i < 17; i++)
        {
            state[i] ^= load64(in + i * 8);
        }

        keccakf1600(state);

        in += SHAKE256_RATE;
        inlen -= SHAKE256_RATE;
    }

    uint8_t *bytes = (uint8_t *)state;
    for(size_t i = 0; i < inlen; i++)
    {
        bytes[i] ^= in[i];
    }

    bytes[inlen] ^= 0x1F;
    bytes[SHAKE256_RATE - 1] ^= 0x80;
    keccakf1600(state);
    while(outlen)
    {
        size_t n = outlen < SHAKE256_RATE ? outlen : SHAKE256_RATE;
        memcpy(out, state, n);
        out += n;
        outlen -= n;
        if(outlen)
        {
            keccakf1600(state);
        }
    }

    /* making sure there is nothing left over */
    memset_s(state, sizeof(state), 0, sizeof(state));
}
