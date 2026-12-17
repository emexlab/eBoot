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
#include <libimg4pq/crypto/shake256.h>
#include <loader/img4.h>
#include <syscfg.h>
#include <nvram.h>

bool img4_bootstrap(struct eboot_info *eboot_info)
{
    /* finding syscfg read-only data for crypto verification */
    img4_this_device.chip = syscfg_get_cpid();
    img4_this_device.ecid = syscfg_get_ecid();
    img4_this_device.board = syscfg_get_bdid();
    img4_this_device.epoch = syscfg_get_cepo();
    if(img4_this_device.ecid == 0)
    {
        printf("[%T:IMG4] ECID is null which is illegal\n");
        return false;
    }

    if(eboot_info != NULL)
    {
        memcpy(img4_this_device.nonce_hash, eboot_info->img4_nonce_hash, IMG4_NONCE_HASH_SIZE);
        memcpy(img4_this_device.im4m_digest, eboot_info->im4m_digest, IMG4_DIGEST_SIZE);
    }
    else
    {
        /* initializing installed boot personalization */
        uint8_t nonce[EMEX64_NVRAM_NONCE_BYTES];
        uint8_t hash[IMG4_NONCE_HASH_SIZE];
        nvram_read_boot_nonce(nonce);
        shake256(hash, sizeof(hash), nonce, sizeof(nonce));
        memcpy(img4_this_device.nonce_hash, hash, sizeof(hash));
    }

    return true;
}

size_t img4_der_size(const uint8_t *buf,
                     size_t max_len)
{
    if(max_len < 2 || buf[0] != 0x30)
    {
        return 0;
    }

    uint8_t len_byte = buf[1];
    if((len_byte & 0x80) == 0)
    {
        size_t total = 2 + (size_t)len_byte;
        return total <= max_len ? total : 0;
    }

    size_t num_octets = len_byte & 0x7f;
    if(num_octets == 0 || num_octets > 4 || max_len < 2 + num_octets)
    {
        return 0;
    }

    size_t content_len = 0;
    for(size_t i = 0; i < num_octets; i++)
    {
        content_len = (content_len << 8) | buf[2 + i];
    }

    size_t total = 2 + num_octets + content_len;
    return total <= max_len ? total : 0;
}
