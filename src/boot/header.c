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

#include <string.h>
#include <boot/header.h>
#include <io/8042.h>

static struct eboot_info __eboot_info_compat_header;

void eboot_header_compatibility_apply(struct e64_boot_info *binfo,
                                      struct eboot_info **info)
{
    if(info == NULL || *info == NULL)
    {
        return;
    }

    /* version 4 compatibility */
    if((*info)->version < 4)
    {
        /*
         * pretty determinstic, if we branch into
         * this we are LLB/eBSS, getting jump_fw'd
         * from a old SecureROM.
         *
         * Quiz question... how do we know which flavour
         * we are supposed to run as?
         *
         * It is easy.. the boot port.. and partition.
         * They are zero when it is eBSS.
         */
        memcpy(&__eboot_info_compat_header, *info, offsetof(struct eboot_info, stage));
        __eboot_info_compat_header.stage = (binfo->boot_device == 0 && binfo->boot_port == 0 && binfo->partition_lba == 0) ? kEBootStageEBSS : kEBootStageLLB;
    }

    /* version 5 compatibility */
    if((*info)->version < 5)
    {
        memcpy(&__eboot_info_compat_header, *info, offsetof(struct eboot_info, mode));
        __eboot_info_compat_header.mode = wait_on_combo(2) != kEBootModeNormal ? kEBootModeDFU : kEBootModeNormal;
    }

    /*
     * don't forget updating, otherwise the next stage
     * thinks, it is LLB or eBSS.
     */
    __eboot_info_compat_header.version = EBOOT_INFO_VERSION;

    /* and now we simply reassign the header ptr */
    *info = &__eboot_info_compat_header;
}
