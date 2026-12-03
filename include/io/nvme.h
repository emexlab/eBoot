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

#ifndef EBOOT_IO_NVME_H
#define EBOOT_IO_NVME_H

#include <fw.h>
#include <io/pcie.h>

#define NVME_PCI_CLASS          0x0108E6
#define NVME_PCI_DEVICE_ID      0x0006
#define NVME_MAX_NAMESPACES     4
#define NVME_LBA_SIZE           512

#define NVME_REG_CAP            0x00
#define NVME_REG_VS             0x08
#define NVME_REG_INTMS          0x10
#define NVME_REG_INTMC          0x18
#define NVME_REG_CC             0x20
#define NVME_REG_CSTS           0x28
#define NVME_REG_AQA            0x30
#define NVME_REG_ASQ            0x38
#define NVME_REG_ACQ            0x40
#define NVME_REG_SQ_TAIL(q)     (0x1000 + (q) * 0x10)
#define NVME_REG_CQ_HEAD(q)     (0x1008 + (q) * 0x10)

#define NVME_CC_EN              (1ULL << 0)
#define NVME_CSTS_RDY           (1ULL << 0)
#define NVME_CSTS_CFS           (1ULL << 1)

#define NVME_ADM_CREATE_SQ      0x01
#define NVME_ADM_CREATE_CQ      0x05
#define NVME_ADM_IDENTIFY       0x06
#define NVME_CMD_READ           0x02

struct nvme_command {
    uint8_t opcode, flags;
    uint16_t cid;
    uint32_t nsid;
    uint64_t reserved, metadata, prp1, prp2;
    uint32_t cdw10, cdw11, cdw12, cdw13, cdw14, cdw15;
};

struct nvme_completion {
    uint32_t result, reserved;
    uint16_t sq_head, sq_id, cid, status;
};

int nvme_init(void);
int nvme_open(uint64_t cfg, uint32_t nsid, uint64_t *sectors);
int nvme_read(uint64_t cfg, uint32_t nsid, uint64_t lba, uint64_t count, void *buffer);
const char *nvme_strerror(int err);

#endif /* EBOOT_IO_NVME_H */
