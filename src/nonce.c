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
#include <string.h>
#include <nonce.h>
#include <nvram.h>
#include <libimg4pq/img4.h>
#include <libimg4pq/crypto/shake256.h>

void eboot_switch_nonce(EBootNonceKind nonceKind)
{
    uint8_t nonce[NVRAM_NONCE_BYTES];
    uint8_t hash[IMG4_NONCE_HASH_SIZE];

    switch(nonceKind)
    {
        case kEBootBootNonce:
            /* initializing installed boot personalization */
            nvram_read_boot_nonce(nonce);
            shake256(hash, sizeof(hash), nonce, sizeof(nonce));
            memcpy(img4_this_device.nonce_hash, hash, sizeof(hash));
            return;
        case kEBootRestoreNonce:
            /* initializing ApNonce generator if needed */
            uint64_t nonce_generator = mmio_read64(NVRAM_BASE + NVRAM_REG_AP_NONCE_GENERATOR);
            if(nonce_generator == 0)
            {
                printf("[%T] ApNonce generator is 0, trying to generate\n");

                /* trying to generate new random number for nonce generator */
                for(uint32_t attempt = 0; attempt < 16 && nonce_generator == 0; attempt++)
                {
                    /* on real hardware it could be the case it is not yet ready */
                    __asm__ __volatile__("rdrnd %0" : "=r"(nonce_generator));
                    if(nonce_generator != 0)
                    {
                        break;
                    }

                    /*
                     * TODO: add a sleep symbol to libc (must be timer based
                     * we don't wanna burn CPU cycles), 2nd of all, we wanna
                     * give TRNG time to setup, and 3rd of all we don't wanna
                     * generate heat in a SecureROM, like at all.
                     *
                     * usleep(500);
                     */
                }

                /* assigning new nonce generator */
                mmio_write64(NVRAM_BASE + NVRAM_REG_AP_NONCE_GENERATOR, nonce_generator);

                /* checking if nonce generator value write was successful */
                nonce_generator = mmio_read64(NVRAM_BASE + NVRAM_REG_AP_NONCE_GENERATOR);
                if(nonce_generator == 0)
                {
                    printf("[%T] ApNonce generator is still 0 which is illegal\n");
                    return;
                }
            }

            /* initializing DFU personalization =3 */
            if(nvram_generate_nonce())
            {
                printf("[%T] ApNonce generation failed\n");
                return;
            }
            nvram_read_nonce(nonce);
            shake256(hash, sizeof(hash), nonce, sizeof(nonce));
            memcpy(img4_this_device.nonce_hash, hash, sizeof(hash));
            return;
        default:
            return;
    }
}
