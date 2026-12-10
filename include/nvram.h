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

#ifndef EBOOT_NVRAM_H
#define EBOOT_NVRAM_H

#include <stddef.h>
#include <stdint.h>
#include <export.h>
#include <config.h>
#if __eBootSource__
#include <fw.h>
#endif /* __eBootSource__ */

#define NVRAM_HEADER_SIZE       16
#define NVRAM_SIG_COMMON        0x70
#define NVRAM_NAME_COMMON       "common"

#if __eBootSource__
#define NVRAM_BASE                      (EMEX64_MMIO_BASE + EMEX64_PAGE_SIZE * 11)
#define NVRAM_BYTES                     0x10000UL

#define NVRAM_REG_NONCE_CTRL            0x10008
#define NVRAM_REG_AP_NONCE              0x10010
#define NVRAM_REG_BOOT_NONCE            0x10030
#define NVRAM_REG_AP_NONCE_GENERATOR    0x10050

#define NVRAM_NONCE_BYTES               32
#define NVRAM_NONCE_GENERATE            1
#define NVRAM_NONCE_COMMIT              2
#endif /* __eBootSource__ */

EBOOT_EXPORT uint8_t nvram_checksum(const uint8_t header[NVRAM_HEADER_SIZE]);
EBOOT_EXPORT int nvram_common(const uint8_t *nvram, size_t size, size_t *offset, size_t *length);
EBOOT_EXPORT int nvram_get(const uint8_t *vars, size_t size, const char *name, const char **value, size_t *value_size);
#if __eBootSource__
EBOOT_EXPORT void nvram_read_boot_args(char *out, uint64_t size);
EBOOT_EXPORT int nvram_ota_update_requested(void);
EBOOT_EXPORT void nvram_read_nonce(uint8_t nonce[NVRAM_NONCE_BYTES]);
EBOOT_EXPORT void nvram_read_boot_nonce(uint8_t nonce[NVRAM_NONCE_BYTES]);
EBOOT_EXPORT int nvram_generate_nonce(void);
#endif /* __eBootSource__ */

#endif /* EBOOT_NVRAM_H */
