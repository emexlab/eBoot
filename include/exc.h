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

#ifndef EBOOT_EXC_H
#define EBOOT_EXC_H

#include <stdint.h>
#include <stdbool.h>
#include <interrupt.h>

void exception_handler(struct fw_frame *frame);

[[noreturn]] void panic(const char *why) __attribute__((noreturn));

bool exception_phys_addr_is_readable(uintptr_t addr);

#endif /* EBOOT_EXC_H */
