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

#include <stdbool.h>
#include <sys/rand.h>

static bool prewarm_done = false;

static uint64_t __rdrnd(void)
{
    if(!prewarm_done)
    {
        /*
         * on a emex64 SoC later this will be
         * necessary, since physical hardware
         * and physical TRNG may not be truly
         * random at the boot. So we prewarm
         * it to make sure randomness is
         * guranteed.
         */
        for(uint8_t i = 0; i < 15; i++)
        {
            uint64_t useless = 0;
            __asm__ __volatile__("rdrnd %0" : "=r"(useless));
            (void)useless;  /* so firebloom stops yapping xD */
        }

        /* now the engine is runnin~ rawrrr */
        prewarm_done = true;
    }

    /* the actual random number generation */
    uint64_t value;
    __asm__ __volatile__("rdrnd %0" : "=r"(value));
    return value;
}

uint8_t randseed(void)
{
    /*
     * masking to 8bit before return
     * lol.
     */
    return (uint8_t)(__rdrnd() & 0xFF);
}

/*
 * okay okay, the only symbol made
 * by a clanker in this thing, I don't
 * know how to mix a seed into a value
 * and for my own defense...
 *
 * RULE 1 OF CRYPTOGRAPHY...
 *
 * NEVER DO YOUR OWN CRYPTOGRAPHY!
 */
static uint64_t mix_seed(uint64_t seed,
                         uint64_t value)
{
    uint64_t z = seed + (value * 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

uint8_t rand8(uint8_t seed)
{
    uint64_t raw = __rdrnd();
    return (uint8_t)(mix_seed((uint64_t)seed, raw) & 0xFF);
}

uint16_t rand16(uint8_t seed)
{
    uint64_t raw = __rdrnd();
    return (uint16_t)(mix_seed((uint64_t)seed, raw) & 0xFFFF);
}

uint32_t rand32(uint8_t seed)
{
    uint64_t raw = __rdrnd();
    return (uint32_t)(mix_seed((uint64_t)seed, raw) & 0xFFFFFFFF);
}

uint64_t rand64(uint8_t seed)
{
    uint64_t raw = __rdrnd();
    return mix_seed((uint64_t)seed, raw);
}
