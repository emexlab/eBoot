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

#include <loader/root.h>
#if __eBootSource__
#include <loader/img4_root.h>

struct img4_root img4_root_master = {
    .public_key = img4_root_public_key,
    .subject = img4_root_subject,
    .subject_size = sizeof(img4_root_subject),
};

#endif /* __eBootSource__ */
