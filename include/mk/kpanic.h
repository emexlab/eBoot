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

/* reference: https://github.com/emexlab/Nyxian/blob/main/Nyxian/LindChain/ProcEnvironment/Surface/libkern/kpanic.h */

#pragma once

#include <stdint.h>

#define KPANIC_BUF_SIZE 1024

[[noreturn]] void kpanic(const char *fmt, ...);
