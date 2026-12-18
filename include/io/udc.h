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

#ifndef EBOOT_IO_UDC_H
#define EBOOT_IO_UDC_H

#include <stdint.h>
#include <stdbool.h>
#include <config.h>

typedef struct {
    bool srtg;
    bool srnm;
} udc_serial_configuration_t;

void udc_init(void);
void udc_detach(void);
bool udc_dfu_run(uint64_t load_addr, uint64_t max_size, size_t *out_size, udc_serial_configuration_t config);

#if !__SecureROM__
typedef int (*udc_recovery_command_fn)(const char *command, const uint8_t *upload, size_t size, char *reply, size_t reply_cap, void *opaque);

static struct {
    uint8_t *chunk;
    uint8_t *image;
    size_t capacity;
    size_t size;
    bool active;
    bool failed;
    bool armed;
    bool leave;
    uint8_t config;
    char reply[256];
    uint16_t reply_len;
    udc_recovery_command_fn command;
    void *opaque;
} recovery;

bool udc_recovery_run(uint64_t load_addr, uint64_t max_size, udc_recovery_command_fn command, void *opaque);
#endif /* !__SecureROM__ */

#endif /* EBOOT_IO_UDC_H */
