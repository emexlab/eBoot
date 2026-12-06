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

#ifndef EBOOT_BOOT_ARGS_POLICY_H
#define EBOOT_BOOT_ARGS_POLICY_H

static const char *const allowed_boot_args[] = {
    "-v",
    "quiet",
    "restore-ui",
    "loglevel=0",
    "loglevel=1",
    "loglevel=2",
    "loglevel=3",
    "loglevel=4",
    "loglevel=5",
    "loglevel=6",
    "loglevel=7",
    NULL
};

#endif /* EBOOT_BOOT_ARGS_POLICY_H */
