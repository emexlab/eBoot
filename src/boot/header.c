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

#include <stdio.h>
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

    /* copy switch */
    switch((*info)->version)
    {
        case 3:
            memcpy(&__eboot_info_compat_header, *info, offsetof(struct eboot_info, stage));
            break;
        case 4:
            memcpy(&__eboot_info_compat_header, *info, offsetof(struct eboot_info, mode));
            break;
        case 5:
            memcpy(&__eboot_info_compat_header, *info, sizeof(struct eboot_info));
            break;
        default:
            break;
    }

    /* compatibility switch */
    switch((*info)->version)
    {
        case 3:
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
            __eboot_info_compat_header.stage = (binfo->boot_device == 0 && binfo->boot_port == 0 && binfo->partition_lba == 0) ? kEBootStageEBSS : kEBootStageLLB;
            [[fallthrough]];
        case 4:
            __eboot_info_compat_header.mode = wait_on_combo(2) != kEBootModeNormal ? kEBootModeDFU : kEBootModeNormal;
            [[fallthrough]];
        default:
            break;
    }

    /* applying correct version information */
    __eboot_info_compat_header.version = EBOOT_INFO_VERSION;
    *info = &__eboot_info_compat_header;
}
