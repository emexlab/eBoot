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

#include <mk/driver/driver_class.h>
#include <mk/vm/vm_address.h>
#include <mk/vm/vm_size.h>
#include <mk/mk_return.h>

typedef (mk_return_t)(*driver_read_t)(natural_t cmd, vm_address_t address, vm_size_t size);
typedef (mk_return_t)(*driver_write_t)(natural_t cmd, vm_address_t address, vm_size_t size);

struct driver {
    /* the header of the driver */
    driver_class_t class;

    /* symbols to act */
    driver_read_t read_fn;
    driver_write_t write_fn
};
