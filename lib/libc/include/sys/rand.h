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

#ifndef __SYS_RAND_H
#define __SYS_RAND_H

#include <stdint.h>

extern uint8_t randseed(void);

extern uint8_t rand8(uint8_t seed);
extern uint16_t rand16(uint8_t seed);
extern uint32_t rand32(uint8_t seed);
extern uint64_t rand64(uint8_t seed);

#endif /* __SYS_RAND_H */
