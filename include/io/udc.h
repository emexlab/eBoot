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

#ifndef EBOOT_IO_UDC_H
#define EBOOT_IO_UDC_H

#include <stdint.h>
#include <stdbool.h>
#include <config.h>

void udc_init(void);
void udc_detach(void);
bool udc_dfu_run(uint64_t load_addr, uint64_t max_size, size_t *out_size);

#if __eBEC__
typedef int (*udc_recovery_command_fn)(const char *command, const uint8_t *upload, size_t size, void *opaque);

bool udc_recovery_run(uint64_t load_addr, uint64_t max_size, udc_recovery_command_fn command, void *opaque);
#endif /* __eBEC__ */

#endif /* EBOOT_IO_UDC_H */
