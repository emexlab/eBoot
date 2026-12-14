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

#ifndef EBOOT_IO_LLBF_H
#define EBOOT_IO_LLBF_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define EMEX64_LLBF_SIZE    0x100000ULL

bool llbf_is_available(void);
bool llbf_read(void *buffer, size_t size);
bool llbf_is_locked(void);
bool llbf_lock(void);

#endif /* EBOOT_IO_LLBF_H */
