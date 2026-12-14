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

#ifndef EBOOT_BANNER_H
#define EBOOT_BANNER_H

#include <boot/header.h>
#include <config.h>

#if __SecureROM__
void banner_output(void);
#else
const char *banner_get_str(EBootStage stage);
void banner_output(EBootStage stage);
#endif /* __SecureROM__ */

#endif /* EBOOT_BANNER_H */
