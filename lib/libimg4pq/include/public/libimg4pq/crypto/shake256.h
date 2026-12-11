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

#ifndef LIBIMG4PQ_CRYPTO_SHAKE256_H
#define LIBIMG4PQ_CRYPTO_SHAKE256_H

#include <stddef.h>
#include <stdint.h>

#define SHAKE256_RATE 136

void shake256(uint8_t *out, size_t outlen, const uint8_t *in, size_t inlen);

#endif /* LIBIMG4PQ_CRYPTO_SHAKE256_H */
