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

#ifndef EBOOT_LOADER_IMG4_H
#define EBOOT_LOADER_IMG4_H

#include <libimg4pq/img4.h>
#include <boot/header.h>

bool img4_bootstrap(struct eboot_info *eboot_info);
size_t img4_der_size(const uint8_t *buf, size_t max_len);

#endif /* EBOOT_LOADER_IMG4_H */
