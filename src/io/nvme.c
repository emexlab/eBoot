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

#include <fw.h>
#include <io/blk.h>
#include <io/nvme.h>
#include <stdio.h>
#include <string.h>
#include <config.h>

#define NVME_DEPTH          16U
#define DMA_ALIGN           8192U
#define POLL_LIMIT          100000000UL
#define NVME_ERR_TIMEOUT    (-1)
#define NVME_ERR_RANGE      (-2)
#define NVME_ERR_RO         (-3)
#define NVME_ERR_DEVICE     (-4)
#define NVME_ERR_PROTO      (-5)

static struct nvme_command admin_sq[NVME_DEPTH] __attribute__((aligned(DMA_ALIGN)));
static struct nvme_completion admin_cq[NVME_DEPTH] __attribute__((aligned(DMA_ALIGN)));
static struct nvme_command io_sq[NVME_DEPTH] __attribute__((aligned(DMA_ALIGN)));
static struct nvme_completion io_cq[NVME_DEPTH] __attribute__((aligned(DMA_ALIGN)));
static uint8_t dma_buf[DMA_ALIGN] __attribute__((aligned(DMA_ALIGN)));

struct nvme_queue {
    struct nvme_command *sq;
    volatile struct nvme_completion *cq;
    uint16_t qid, depth, tail, head, cid, phase;
};

struct nvme_namespace {
    struct blkdev blk;
    uint32_t nsid;
};

static struct nvme_queue admin, io;
static struct nvme_namespace disks[NVME_MAX_NAMESPACES];
static uint64_t ns_size[NVME_MAX_NAMESPACES];
static struct pcie_dev controller;
static uint32_t page_size;
static int ready, disk_count;

static void barrier(void)
{
    /* no, not nop again like in the linux port previously weeks ago */
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
}

static uint64_t reg_read(uint64_t reg)
{
    return pcie_bar_read(&controller, 0, reg);
}

static void reg_write(uint64_t reg,
                      uint64_t value)
{
    pcie_bar_write(&controller, 0, reg, value);
}

static int wait_ready(int want)
{
    for(uint64_t i = 0; i < POLL_LIMIT; i++)
    {
        uint64_t status = reg_read(NVME_REG_CSTS);
        if(want && (status & NVME_CSTS_CFS))
        {
            return NVME_ERR_DEVICE;
        }
        if(((status & NVME_CSTS_RDY) != 0) == want)
        {
            return 0;
        }
    }
    return NVME_ERR_TIMEOUT;
}

static int fail(int err)
{
    ready = 0;
    reg_write(NVME_REG_CC, 0);
    pcie_enable(&controller, PCIE_CONTROL_MEM);
    return err;
}

static void queue_init(struct nvme_queue *q,
                       uint16_t id,
                       uint16_t depth,
                       struct nvme_command *sq,
                       struct nvme_completion *cq)
{
    memset(sq, 0, NVME_DEPTH * sizeof(*sq));
    memset(cq, 0, NVME_DEPTH * sizeof(*cq));
    *q = (struct nvme_queue){ .sq = sq, .cq = cq, .qid = id, .depth = depth, .phase = 1 };
}

static int submit(struct nvme_queue *q,
                  struct nvme_command *cmd)
{
    cmd->cid = ++q->cid;
    q->sq[q->tail] = *cmd;
    q->tail = (q->tail + 1) % q->depth;
    barrier();
    reg_write(NVME_REG_SQ_TAIL(q->qid), q->tail);

    volatile struct nvme_completion *c = &q->cq[q->head];
    for(uint64_t i = 0; i < POLL_LIMIT; i++)
    {
        uint16_t status = c->status;
        if((status & 1) == q->phase)
        {
            barrier();
            if(c->cid != cmd->cid || c->sq_id != q->qid || c->sq_head != q->tail)
            {
                return fail(NVME_ERR_PROTO);
            }
            if(++q->head == q->depth)
            {
                q->head = 0;
                q->phase ^= 1;
            }
            barrier();
            reg_write(NVME_REG_CQ_HEAD(q->qid), q->head);
            return status >> 1;
        }
        if(reg_read(NVME_REG_CSTS) & NVME_CSTS_CFS)
        {
            return fail(NVME_ERR_DEVICE);
        }
    }
    return fail(NVME_ERR_TIMEOUT);
}

static int identify(uint32_t nsid, uint32_t cns)
{
    struct nvme_command cmd = { .opcode = NVME_ADM_IDENTIFY, .nsid = nsid, .prp1 = (uint64_t)dma_buf, .cdw10 = cns };
    memset(dma_buf, 0, sizeof(dma_buf));
    return submit(&admin, &cmd);
}

static uint64_t rd64(const uint8_t *p)
{
    uint64_t v = 0;
    for(unsigned i = 0; i < 8; i++)
    {
        v |= (uint64_t)p[i] << (8 * i);
    }
    return v;
}

static int start(const struct pcie_dev *ctrl)
{
    if(ready)
    {
        return controller.cfg == ctrl->cfg ? 0 : NVME_ERR_DEVICE;
    }
    if(!ctrl->bar[0] || ctrl->bar_size[0] < 0x1020)
    {
        return NVME_ERR_DEVICE;
    }
    controller = *ctrl;
    pcie_enable(&controller, PCIE_CONTROL_MEM);
    reg_write(NVME_REG_CC, 0);
    int err = wait_ready(0);
    if(err)
    {
        return fail(err);
    }

    uint64_t cap = reg_read(NVME_REG_CAP);
    unsigned mps = (cap >> 48) & 15;
    unsigned mpsmax = (cap >> 52) & 15;
    unsigned depth = (cap & 0xffff) + 1;
    if(mps > 1 || mps > mpsmax || depth < 2)
    {
        return fail(NVME_ERR_DEVICE);
    }
    if(depth > NVME_DEPTH)
    {
        depth = NVME_DEPTH;
    }
    page_size = 4096U << mps;
    queue_init(&admin, 0, (uint16_t)depth, admin_sq, admin_cq);
    queue_init(&io, 1, (uint16_t)depth, io_sq, io_cq);
    memset(ns_size, 0, sizeof(ns_size));

    reg_write(NVME_REG_INTMS, 0xffffffffU);
    reg_write(NVME_REG_AQA, ((uint64_t)(depth - 1) << 16) | (depth - 1));
    reg_write(NVME_REG_ASQ, (uint64_t)admin_sq);
    reg_write(NVME_REG_ACQ, (uint64_t)admin_cq);
    barrier();
    pcie_enable(&controller, PCIE_CONTROL_MEM | PCIE_CONTROL_MASTER);
    reg_write(NVME_REG_CC, NVME_CC_EN | ((uint64_t)mps << 7) | (6ULL << 16) | (4ULL << 20));
    err = wait_ready(1);
    if(err)
    {
        return fail(err);
    }

    err = identify(0, 1);
    if(err)
    {
        return fail(err);
    }

    verbosef("[" __target_label__ ":NVMeIO] controller at 00:%02x.%u, v%lu.%lu, %u queue entries\n", controller.dev, controller.fn, reg_read(NVME_REG_VS) >> 16, (reg_read(NVME_REG_VS) >> 8) & 0xff, depth);

    struct nvme_command cmd = { .opcode = NVME_ADM_CREATE_CQ, .prp1 = (uint64_t)io_cq, .cdw10 = ((depth - 1) << 16) | 1, .cdw11 = 1 };
    err = submit(&admin, &cmd);
    if(err)
    {
        return fail(err);
    }
    cmd = (struct nvme_command){ .opcode = NVME_ADM_CREATE_SQ, .prp1 = (uint64_t)io_sq, .cdw10 = ((depth - 1) << 16) | 1, .cdw11 = (1U << 16) | 1 };
    err = submit(&admin, &cmd);
    if(err)
    {
        return fail(err);
    }

    ready = 1;
    for(uint32_t id = 1; id <= NVME_MAX_NAMESPACES; id++)
    {
        err = identify(id, 0);
        if(err < 0)
        {
            return fail(err);
        }
        if(err)
        {
            continue;
        }
        uint64_t sectors = rd64(dma_buf);
        unsigned format = dma_buf[26] & 15;
        const uint8_t *lbaf = dma_buf + 128 + format * 4;
        if(!sectors || format > dma_buf[25] || lbaf[0] || lbaf[1] || lbaf[2] != 9 || sectors > UINT64_MAX / NVME_LBA_SIZE)
        {
            continue;
        }
        ns_size[id - 1] = sectors;
    }
    return 0;
}

int nvme_open(uint64_t cfg,
              uint32_t nsid,
              uint64_t *sectors)
{
    if(!nsid || nsid > NVME_MAX_NAMESPACES || !sectors)
    {
        return NVME_ERR_DEVICE;
    }
    uint64_t ecam = mmio_read64(PCIE_RC_BASE + PCIE_RC_REG_ECAM_BASE);
    if(cfg < ecam || cfg - ecam >= (32ULL << 16) || (cfg - ecam) % 8192)
    {
        return NVME_ERR_DEVICE;
    }
    uint64_t id = mmio_read64(cfg + PCIE_CFG_ID);
    if(((id >> 32) & 0xffffff) != NVME_PCI_CLASS)
    {
        return NVME_ERR_DEVICE;
    }
    struct pcie_dev ctrl = { .cfg = cfg };
    ctrl.bar[0] = mmio_read64(cfg + PCIE_CFG_BAR(0));
    ctrl.bar_size[0] = mmio_read64(cfg + PCIE_CFG_BAR_SIZE(0));
    ctrl.dev = (uint8_t)((cfg - ecam) >> 16);
    ctrl.fn = ((cfg - ecam) >> 13) & 7;
    int err = start(&ctrl);
    if(err)
    {
        return err;
    }
    *sectors = ns_size[nsid - 1];
    return *sectors ? 0 : NVME_ERR_DEVICE;
}

int nvme_read(uint64_t cfg,
              uint32_t nsid,
              uint64_t lba,
              uint64_t count,
              void *buffer)
{
    if(!ready || cfg != controller.cfg || !nsid || nsid > NVME_MAX_NAMESPACES || !ns_size[nsid - 1])
    {
        return NVME_ERR_DEVICE;
    }
    uint64_t sectors = ns_size[nsid - 1];
    if(lba > sectors || count > sectors - lba || count > SIZE_MAX / NVME_LBA_SIZE || (count && !buffer))
    {
        return NVME_ERR_RANGE;
    }
    uint8_t *out = buffer;
    while(count)
    {
        uint32_t n = page_size / NVME_LBA_SIZE;
        if(count < n)
        {
            n = (uint32_t)count;
        }
        struct nvme_command cmd = { .opcode = NVME_CMD_READ, .nsid = nsid, .prp1 = (uint64_t)dma_buf, .cdw10 = (uint32_t)lba, .cdw11 = (uint32_t)(lba >> 32), .cdw12 = n - 1 };
        int err = submit(&io, &cmd);
        if(err)
        {
            return err;
        }
        memcpy(out, dma_buf, n * NVME_LBA_SIZE);
        out += n * NVME_LBA_SIZE;
        lba += n;
        count -= n;
    }
    return 0;
}

const char *nvme_strerror(int err)
{
    switch(err)
    {
        case 0:
            return "ok";
        case NVME_ERR_TIMEOUT:
            return "timeout";
        case NVME_ERR_RANGE:
            return "out of range";
        case NVME_ERR_RO:
            /* bruh we only read anyways */
            return "read only";
        case NVME_ERR_DEVICE:
            return "controller or namespace unavailable";
        case NVME_ERR_PROTO:
            return "invalid completion";
        default:
            return "NVMe command failed";
    }
}

static int blk_read(struct blkdev *b,
                    uint64_t lba,
                    uint64_t count,
                    void *buffer)
{
    struct nvme_namespace *d = (struct nvme_namespace *)b;
    return nvme_read(b->ctrl->cfg, d->nsid, lba, count, buffer);
}

static int blk_write(struct blkdev */*b*/,
                     uint64_t /*lba*/,
                     uint64_t /*count*/,
                     const void */*buffer*/)
{
    /* only ro!  */
    return NVME_ERR_RO;
}

static const char *blk_error(struct blkdev */*b*/,
                             int err)
{
    return nvme_strerror(err);
}

int nvme_init(void)
{
    if(disk_count)
    {
        return disk_count;
    }

    struct pcie_dev *ctrl = pcie_find_class(NVME_PCI_CLASS, 0);
    if(!ctrl)
    {
        return 0;
    }

    int err = start(ctrl);
    if(err)
    {
        printf("[" __target_label__ ":NVMeIO] initialization failed (%d)\n", err);
        return 0;
    }

    for(uint32_t id = 1; id <= NVME_MAX_NAMESPACES; id++)
    {
        if(!ns_size[id - 1])
        {
            continue;
        }
        struct nvme_namespace *d = &disks[disk_count];
        d->nsid = id;
        memcpy(d->blk.name, "nvme0", 6);
        d->blk.name[4] = (char)('0' + disk_count);
        d->blk.kind = BLK_KIND_NVME;
        d->blk.ctrl = &controller;
        d->blk.port = (int)id;
        d->blk.sectors = ns_size[id - 1];
        d->blk.readonly = 1;
        d->blk.read = blk_read;
        d->blk.write = blk_write;
        d->blk.strerror = blk_error;
        blk_register(&d->blk);
        printf("[NVMe] %s (namespace %u): ", d->blk.name, id);
        fw_put_size(d->blk.sectors * NVME_LBA_SIZE);
        printf(", read only\n");
        disk_count++;
    }

    return disk_count;
}
