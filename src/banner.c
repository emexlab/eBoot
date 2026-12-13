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

#include <banner.h>
#include <stdio.h>
#include <config.h>
#include <build_version.h>
#include <syscfg.h>

#ifdef EBOOT_FIREBLOOM
#define FIREBLOOM_BANNER_STR    ":: 🔥🌸\tMicrokernel %s for %s, Copyright 2026, emexLabs\n"
#else
#define FIREBLOOM_BANNER_STR    "::\tMicrokernel %s for %s, Copyright 2026, emexLabs\n"
#endif /* EBOOT_FIREBLOOM */

#if __SecureROM__
#define BANNER_FMT \
    "SecureROM for emex64si, Copyright 2026, emexLabs\n" \
    SECUREROM_BUILD_STYLE "\n" \
    EBOOT_BUILD_TAG "\n"
#else
#define BANNER_FMT \
    "=======================================\n" \
    "::\n" \
    FIREBLOOM_BANNER_STR \
    "::\n" \
    "::\t%s boot, Board 0x%llx (%sap)/Rev 0x%llx\n" \
    "::\n" \
    "::\tBUILD_TAG: " EBOOT_BUILD_TAG "\n" \
    "::\n" \
    "::\tUUID: %s\n" \
    "::\n" \
    "::\tBUILD_STYLE: RELEASE\n" \
    "::\n" \
    "=======================================\n"

extern const uint8_t __build_id_start[] __attribute__((visibility("hidden")));
extern const uint8_t __build_id_end[] __attribute__((visibility("hidden")));

extern const uint8_t __build_id_start[] __attribute__((visibility("hidden")));
extern const uint8_t __build_id_end[] __attribute__((visibility("hidden")));

static uint32_t note_rd32(const uint8_t *p)
{
    return (uint32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

static void get_binary_uuid(char out[37])
{
    static const char hex[] = "0123456789ABCDEF";
    static const uint8_t zero_uuid[16] = {0};
    const uint8_t *u = zero_uuid;

    uintptr_t start = (uintptr_t)__build_id_start;
    uintptr_t end = (uintptr_t)__build_id_end;
    if(end >= start && (end - start) >= 32)
    {
        const uint8_t *note = __build_id_start;
        uint32_t namesz = note_rd32(note + 0);
        uint32_t descsz = note_rd32(note + 4);
        uint32_t type = note_rd32(note + 8);

        if(namesz == 4 && descsz >= 16 && type == 3 &&
           note[12] == 'G' &&
           note[13] == 'N' &&
           note[14] == 'U' &&
           note[15] == '\0')
        {
            u = note + 16;
        }
    }

    size_t pos = 0;
    for(size_t i = 0; i < 16; i++)
    {
        if(i == 4 || i == 6 || i == 8 || i == 10)
        {
            out[pos++] = '-';
        }
        out[pos++] = hex[(u[i] >> 4) & 0xFU];
        out[pos++] = hex[u[i] & 0xFU];
    }
    out[pos] = '\0';
}

#endif /* __SecureROM__ */

#if __SecureROM__
void put_banner(void)
#else
void put_banner(EBootStage stage)
#endif /* __SecureROM__ */
{
#if __SecureROM__
    verbosef(BANNER_FMT);
#else
    char uuid[37];
    get_binary_uuid(uuid);
    const char *chipset = syscfg_get_chipset_str();
    const char *bootstr = (stage == kEBootStageEBSS || stage == kEBootStageEBEC) ? "Remote" : "Local";
    verbosef(BANNER_FMT, put_tlabel_get(), chipset, bootstr, syscfg_get_bdid(), chipset, syscfg_get_cprv(), uuid);
#endif /* __SecureROM__ */
}
