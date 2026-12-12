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

#include <banner.h>
#include <stdio.h>
#include <config.h>
#include <build_version.h>

#if __SecureROM__
const char *banner =
"=======================================\n"
"::\n"
":: SecureROM for emex64si, Copyright 2026, emexLabs\n"
"::\n"
"::      BUILD_TAG: SecureROM-" SECUREROM_VERSION_STR "\n"
"::\n"
"::      BUILD_STYLE: " SECUREROM_BUILD_STYLE "\n"
"::\n"
"=======================================\n";
#else
const char *banner =
"=======================================\n"
"::\n"
#if __eBoot__
":: 🔥🌸 Microkernel " __target_label__ " for e26500ap, Copyright 2026, emexLabs\n"
#else
":: 🔥🌸 " __target_label__ " for e26500ap, Copyright 2026, emexLabs\n"
#endif /* __eBoot__ */
"::\n"
"::      Local boot, Board 0x02 (e26500ap)/Rev 0xf"
"::\n"
"::      BUILD_TAG: eBoot-" SECUREROM_VERSION_STR "\n"
/*
 * later...
 *
 * "::\n"
 * "::      UUID: "
 */
"::\n"
"::      BUILD_STYLE: " SECUREROM_BUILD_STYLE "\n"
"::\n"
"=======================================\n";
#endif /* __SecureROM__ */

void put_banner(void)
{
    verbosef("%s", banner);
}
