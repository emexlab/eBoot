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

#ifndef EBOOT_IO_8042_H
#define EBOOT_IO_8042_H

#include <stdint.h>
#include <interrupt.h>

typedef enum {
    kBootModeNormal = 0,
    kBootModeDFU,
    kBootModeRecovery,
} BootMode;

BootMode wait_on_combo(uint64_t sec);

#endif /* EBOOT_IO_8042_H */
