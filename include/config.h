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

#pragma once

#ifndef __SecureROM__
#define __SecureROM__ 0
#endif /* __SecureROM__ */

#ifndef __eBootSource__
#define __eBootSource__ 0
#endif /* __eBootSource__ */

/*
 * enables the experimental
 * micro kernel feature.
 */
#ifndef EBOOT_MK_EXPERIMENTAL
#define EBOOT_MK_EXPERIMENTAL 0
#endif /* EBOOT_MK_EXPERIMENTAL */

/*
 * enables development only features
 * like syscfg changes and development
 * builds are more verbose.
 */
#ifndef EBOOT_BUILD_STYLE_DEVELOPMENT
#define EBOOT_BUILD_STYLE_DEVELOPMENT 0
#endif /* EBOOT_BUILD_STYLE_DEVELOPMENT */
