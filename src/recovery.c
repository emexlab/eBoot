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
#include <stdlib.h>
#include <recovery.h>
#include <string.h>
#include <boot/boot_args_policy.h>
#include <loader/image.h>
#include <loader/root.h>
#include <kcboot.h>
#include <build_version.h>
#include <io/udc.h>
#include <gui.h>
#include <sys/reboot.h>
#include <sys/pack.h>

static bool boot_args_allowed(const char *args)
{
    while(*args)
    {
        while(*args == ' ')
        {
            args++;
        }

        if(!*args)
        {
            break;
        }

        const char *start = args;

        while(*args && *args != ' ')
        {
            args++;
        }

        size_t length = (size_t)(args - start);
        bool allowed = false;

        for(size_t i = 0; allowed_boot_args[i]; i++)
        {
            const char *entry = allowed_boot_args[i];

            if(strlen(entry) == length &&
               memcmp(start, entry, length) == 0)
            {
                allowed = true;
                break;
            }
        }

        if(!allowed)
        {
            return false;
        }
    }

    return true;
}

static bool parse_rgb_component(const char **args,
                                uint8_t *out)
{
    const char *p = *args;
    while(*p == ' ')
    {
        p++;
    }
    if(*p < '0' || *p > '9')
    {
        return false;
    }
    unsigned int value = 0;
    while(*p >= '0' && *p <= '9')
    {
        value = value * 10 + (unsigned int)(*p++ - '0');
        if(value > 255)
        {
            return false;
        }
    }
    if(*p != ' ' && *p != '\0')
    {
        return false;
    }
    *out = (uint8_t)value;
    *args = p;
    return true;
}

static int factory_recovery_command(const char *command,
                                    const uint8_t *upload,
                                    size_t size,
                                    char *reply,
                                    size_t reply_cap,
                                    void *opaque)
{
    (void)upload;
    (void)size;
    (void)reply;
    (void)reply_cap;
    (void)opaque;

    if(strncmp(command, "getsysenv", 9) == 0 && (command[9] == ' ' || command[9] == '\0'))
    {
        const char *var = command + 9;
        while(*var == ' ')
        {
            var++;
        }

        uint64_t packed_var = pack_name(var);
        if(packed_var == UINT64_MAX)
        {
            printf("[%T] too long or malformed variable name\n");
            return -1;
        }

        uint64_t value = 0;
        switch(packed_var)
        {
            /* read-only configuration */
            case PACK('m','v','e','r'):
                value = mmio_read64(EMEX64_SYSCFG_RCFG_REG_MVER);
                break;
            case PACK('e','c','i','d'):
                value = mmio_read64(EMEX64_SYSCFG_RCFG_REG_ECID);
                break;
            case PACK('c','p','i','d'):
                value = mmio_read64(EMEX64_SYSCFG_RCFG_REG_CPID);
                break;
            case PACK('b','d','i','d'):
                value = mmio_read64(EMEX64_SYSCFG_RCFG_REG_BDID);
                break;
            case PACK('c','p','r','o'):
                value = mmio_read64(EMEX64_SYSCFG_RCFG_REG_CPRO);
                break;
            case PACK('c','s','e','c'):
                value = mmio_read64(EMEX64_SYSCFG_RCFG_REG_CSEC);
                break;
            case PACK('c','e','p','o'):
                value = mmio_read64(EMEX64_SYSCFG_RCFG_REG_CEPO);
                break;
            case PACK('s','d','o','m'):
                value = mmio_read64(EMEX64_SYSCFG_RCFG_REG_SDOM);
                break;
            case PACK('c','p','r','v'):
                value = mmio_read64(EMEX64_SYSCFG_RCFG_REG_CPRV);
                break;
            
            /* writable configuration */
            case PACK('l','o','c','k'):
                value = mmio_read64(EMEX64_SYSCFG_WCFG_REG_LOCK);
                break;
            case PACK('s','r','n','m'):
            {
                /* alright guys */
                uint64_t parts[2] = {
                    mmio_read64(EMEX64_SYSCFG_WCFG_REG_SRNM),
                    mmio_read64(EMEX64_SYSCFG_WCFG_REG_SRNM + 0x08),
                };

                /* unpack, packed strings */
                char out_a[32];
                int32_t len = unpack_name(parts[0], out_a, (int32_t)sizeof(out_a));
                if(len == -1)
                {
                    printf("[%T] malformed serial number\n");
                    return -1;
                }

                char out_b[32];
                len = unpack_name(parts[1], out_b, (int32_t)sizeof(out_b));
                if(len == -1)
                {
                    printf("[%T] malformed serial number\n");
                    return -1;
                }

                printf("[%T] %s%s\n", out_a, out_b);
                return 0;
            }
            default:
                printf("[%T] unknown syscfg variable\n");
                return -1;
        }

        printf("[%T] 0x%llx\n", value);
        return 0;
    }
    else if(strncmp(command, "setsysenv", 9) == 0 && (command[9] == ' ' || command[9] == '\0'))
    {
        return 0;
    }

    return -1;
}

static int recovery_command_safe(const char *command, /* to be deprecated slowly */
                                 int argc,
                                 char **argv,
                                 const uint8_t *upload,
                                 size_t size,
                                 char *reply,
                                 size_t reply_cap,
                                 void *opaque)
{
    (void)argc;
    (void)argv;

    if(strncmp(command, "help", 4) == 0 && (command[4] == ' ' || command[4] == '\0'))
    {
        struct recovery_context *ctx = opaque;

        printf(
            "command list:\n"
            "help        display this list\n"
        );

        if(ctx->einfo->stage == kEBootStageEBoot)
        {
            printf(
                "fsboot      boot existing kernelcache from file system\n"
            );
        }

        printf(
            "bootx       boot the loaded kernelcache\n"
            "ramdisk     load a ramdisk\n"
            "setpicture  set the display image\n"
            "bgcolor     set the display background color\n"
            "getenv      retrieve an environment variable\n"
            "setenv      set an environment variable\n"
            "saveenv     save environment to NVRAM\n"
            "reboot      reboot the device\n"
            "status      display recovery status\n"
        );

        if(ctx->factory_mode)
        {
            printf(
                "getsysenv   retrieve an syscfg variable\n"
                "setsysenv   set an syscfg variable\n"
            );
        }

        return 0;
    }
    else if(strncmp(command, "boot-args", 9) == 0 && (command[9] == ' ' || command[9] == '\0'))
    {
        struct recovery_context *ctx = opaque;

        if(ctx == NULL || ctx->info == NULL)
        {
            return -1;
        }

        const char *args = command + 9;

        if(!boot_args_allowed(args))
        {
            printf("[%T] unauthorized boot arguments rejected\n");
            return -1;
        }

        while(*args == ' ')
        {
            args++;
        }

        size_t args_len = strlen(args);

        if(args_len >= sizeof(ctx->info->cmdline))
        {
            printf("[%T] boot arguments too long\n");
            return -1;
        }

        memset(ctx->info->cmdline, 0, sizeof(ctx->info->cmdline));
        memcpy(ctx->info->cmdline, args, args_len);

        verbosef("[%T] boot-args: '%s'\n", ctx->info->cmdline);

        return 0;
    }
    else if(strcmp(command, "setpicture 0") == 0)
    {
        if(upload == NULL || size == 0)
        {
            printf("[%T] no image uploaded\n");
            return -1;
        }

        struct img4_image image;
        int err = img4_verify(upload, size, EBOOT_LOADER_IMAGE_LOGO_TYPE, &img4_root_master, &img4_this_device, &image, true);

        if(err != IMG4_OK)
        {
            printf("[%T] logo rejected: %s\n", img4_error(err));
            return -1;
        }
        verbosef("[%T] logo signature valid\n");

        const char *why = gui_draw_logo(image.data, image.size);
        if(why != NULL)
        {
            printf("[%T] logo error: %s\n", why);
            return -1;
        }
        verbosef("[%T] logo displayed\n");
        return 0;
    }
    else if(strcmp(command, "boot-manifest") == 0)
    {
        struct recovery_context *ctx = opaque;
        if(ctx->boot_manifest_locked)
        {
            printf("[%T] install manifest authorization failed, because a other one was already authorized\n");
            return -1;
        }

        struct img4_image image;
        if(!ctx || !ctx->einfo || ctx->einfo->magic != EBOOT_INFO_MAGIC || ctx->einfo->version != EBOOT_INFO_VERSION)
        {
            return -1;
        }

        bool pinned = (ctx->einfo->stage == kEBootStageEBEC);
        ctx->einfo->im4m_flags &= ~EBOOT_IM4M_INSTALL;
        memset(ctx->einfo->install_im4m_digest, 0, 64);
        if(!upload || !size || img4_verify(upload, size, EBOOT_LOADER_IMAGE_BOOTMANIFEST_TYPE, &img4_root_master, &img4_this_device, &image, pinned) != IMG4_OK || image.size != 64 || image.kbag_count != 0)
        {
            printf("[%T] install manifest authorization rejected\n");
            return -1;
        }

        memcpy(img4_this_device.im4m_digest, image.im4m_digest, IMG4_DIGEST_SIZE);
        memcpy(ctx->einfo->im4m_digest, image.im4m_digest, IMG4_DIGEST_SIZE);
        memcpy(ctx->einfo->install_im4m_digest, image.data, 64);
        ctx->einfo->im4m_flags |= EBOOT_IM4M_INSTALL;
        verbosef("[%T] install manifest authorized\n");

        ctx->boot_manifest_locked = true;

        return 0;
    }
    else if(strcmp(command, "fsboot") == 0)
    {
        struct recovery_context *ctx = opaque;

        if(ctx->einfo->stage != kEBootStageEBoot)
        {
            printf("[%T] cannot boot existing kernelcache from remote booted eBoot\n");
            return -1;
        }

        udc_detach();
        return 1;
    }
    else if(strcmp(command, "bootx") == 0)
    {
        struct recovery_context *ctx = opaque;
        if(ctx == NULL || upload == NULL || size == 0)
        {
            printf("[%T] no kernelcache uploaded\n");
            return -1;
        }

        struct img4_image image;
        int err = img4_verify(upload, size, EBOOT_LOADER_IMAGE_RESTOREKCACHE_TYPE, &img4_root_master, &img4_this_device, &image, true);
        if(err != IMG4_OK)
        {
            printf("[%T] kernelcache rejected: %s\n", img4_error(err));
            return -1;
        }
        verbosef("[%T] kernelcache signature valid\n");

        free(ctx->upload_buf);
        kernelcache_boot(&image, ctx->symtab, ctx->info, ctx->einfo, ctx->ramdisk_base, ctx->ramdisk_size, true, true);
        size_t upload_capacity = (malloc_max_aligned(EMEX64_PAGE_SIZE) / 2) & ~(size_t)(EMEX64_PAGE_SIZE - 1);
        ctx->upload_buf = memalign(EMEX64_PAGE_SIZE, upload_capacity);
        if(ctx->upload_buf == NULL)
        {
            printf("[%T] out of memory for recovery upload buffer\n");
            goto fail;
        }

        return -1;
    }
    else if(strcmp(command, "ramdisk") == 0)
    {
        struct recovery_context *ctx = opaque;

        if(!ctx || !upload || !size)
        {
            return -1;
        }

        struct img4_image image;
        int err = img4_verify(upload, size, EBOOT_LOADER_IMAGE_RESTORERAMDISK_TYPE, &img4_root_master, &img4_this_device, &image, true);
        if(err != IMG4_OK)
        {
            printf("[%T] ramdisk rejected: %s\n", img4_error(err));
            return -1;
        }

        if(image.size == 0 || image.size > SIZE_MAX)
        {
            printf("[%T] invalid ramdisk size\n");
            return -1;
        }

        verbosef("[%T] ramdisk signature valid\n");

        free(ctx->ramdisk_buf);
        ctx->ramdisk_buf = NULL;
        ctx->ramdisk_base = 0;
        ctx->ramdisk_size = 0;

        void *rdsk_buf = memalign(EMEX64_PAGE_SIZE, (size_t)image.size);
        if(rdsk_buf == NULL)
        {
            printf("[%T] out of memory for ramdisk (%llu bytes)\n", (unsigned long long)image.size);
            return -1;
        }

        memmove(rdsk_buf, image.data, (size_t)image.size);

        ctx->ramdisk_buf = rdsk_buf;
        ctx->ramdisk_base = (uint64_t)(uintptr_t)rdsk_buf;
        ctx->ramdisk_size = image.size;

        verbosef("[%T] ramdisk loaded at %p, size=%llu\n", rdsk_buf, (unsigned long long)ctx->ramdisk_size);
        return 0;
    }
    else if(strncmp(command, "getenv", 6) == 0 && (command[6] == ' ' || command[6] == '\0'))
    {
        const char *var = command + 6;
        while(*var == ' ')
        {
            var++;
        }

        const char *val = NULL;
        if(strcmp(var, "build-version") == 0)
        {
            val = EBOOT_BUILD_TAG;
        }
        else if(strcmp(var, "build-style") == 0)
        {
            val = "RELEASE";
        }

        if(val != NULL && reply != NULL && reply_cap > 0)
        {
            size_t len = strlen(val);
            if(len >= reply_cap)
            {
                len = reply_cap - 1;
            }
            memcpy(reply, val, len);
            reply[len] = '\0';
        }

        return 0;
    }
    else if(strncmp(command, "setenv ", 7) == 0)
    {
        const char *var = command + 7;
        while(*var == ' ')
        {
            var++;
        }

        if(strncmp(var, "boot-args ", 10) == 0 || strncmp(var, "restore-boot-args ", 18) == 0)
        {
            struct recovery_context *ctx = opaque;
            if(ctx == NULL || ctx->info == NULL)
            {
                return -1;
            }

            const char *val = strchr(var, ' ');
            while(val && *val == ' ')
            {
                val++;
            }

            size_t len = val ? strlen(val) : 0;
            if(len >= sizeof(ctx->info->cmdline))
            {
                return -1;
            }

            if(!val || !boot_args_allowed(val))
            {
                printf("[%T] unauthorized boot arguments rejected\n");
                return -1;
            }

            memset(ctx->info->cmdline, 0, sizeof(ctx->info->cmdline));
            if(len > 0)
            {
                memcpy(ctx->info->cmdline, val, len);
            }
        }

        return 0;
    }
    else if(strcmp(command, "saveenv") == 0 || strcmp(command, "clearenv") == 0)
    {
        return 0;
    }
    else if(strcmp(command, "reset") == 0 || strcmp(command, "reboot") == 0)
    {
        udc_detach();
        reboot(RB_AUTBOOT);
    }
    else if(strncmp(command, "bgcolor", 7) == 0 && (command[7] == ' ' || command[7] == '\0'))
    {
        const char *args = command + 7;
        uint8_t r, g, b;
        if(!parse_rgb_component(&args, &r) || !parse_rgb_component(&args, &g) || !parse_rgb_component(&args, &b))
        {
            printf("usage: bgcolor <red> <green> <blue>\n");
            return -1;
        }

        while(*args == ' ')
        {
            args++;
        }

        if(*args != '\0')
        {
            printf("usage: bgcolor <red> <green> <blue>\n");
            return -1;
        }

        if(!gui_set_bgcolor(r, g, b))
        {
            printf("[%T:GUI] display unavailable\n");
            return -1;
        }

        return 0;
    }

    struct recovery_context *ctx = opaque;
    if(ctx->factory_mode)
    {
        return factory_recovery_command(command, upload, size, reply, reply_cap, opaque);
    }

    return -1;

fail:
    udc_detach();
    for(;;)
    {
        reboot(RB_AUTBOOT);
    }
}

int recovery_command(const char *command,
                     const uint8_t *upload,
                     size_t size,
                     char *reply,
                     size_t reply_cap,
                     void *opaque)
{
    /*
     * we have to build a proper argv array
     * for simplicity reasons and for
     * security reasons.
     */
    int argc = 0;
    char **argv = NULL;

    /*
     * raw, because due to AI usage in the
     * last weeks caused by Tap1x retarded
     * ideas, we need to therapy away
     * the AI retardness out of my head
     * with more and more complex problems
     * to solve again.
     *
     * getenv build-style
     */
    const char *argument_cursor = command;
    for(;;)
    {
        /* assembling the array */
        if(argv == NULL)
        {
            argv = malloc(sizeof(char*));
            argv[argc] = NULL;
        }
        else
        {
            argc++; /* reitterating means that we are now in the next slot */
            char **argv_new = realloc(argv, sizeof(char*) * (size_t)(argc + 1));
            if(argv_new == NULL)
            {
                /* releasing active array */
                for(int i = 0; argv[i] != NULL; i++)
                {
                    free(argv[i]);
                }
                free(argv);
                printf("[%T] out of memory\n");
                return -1;
            }
            argv = argv_new;
            argv[argc] = NULL;
        }

        /*
         * adjust argument_cursor till it points
         * at the next argument.
         */
        for(;;)
        {
            if(*argument_cursor == '\0')
            {
                goto argument_array_over;
            }

            if(*argument_cursor != ' ')
            {
                break;
            }
            argument_cursor++;
        }

        /* calculating argument bounds */
        const char *argument_prev = argument_cursor;
        for(;;)
        {
            if(*argument_cursor == '\0')
            {
                break;
            }

            if(*argument_cursor == ' ')
            {
                break;
            }
            argument_cursor++;
        }

        /* now the final assembly of the argument */
        size_t argument_len = (size_t)((uintptr_t)argument_cursor - (uintptr_t)argument_prev);
        argv[argc] = malloc(argument_len + 1);
        if(argv[argc] == NULL)
        {
            for(int i = 0; argv[i] != NULL; i++)
            {
                free(argv[i]);
            }
            free(argv);
            printf("[%T] out of memory\n");
            return -1;
        }
        memcpy(argv[argc], argument_prev, argument_len);
        argv[argc][argument_len] = '\0';
    }
argument_array_over:

    printf("[%T] command='%s', size=%llu, argc=%d\n", command, (unsigned long long)size, argc);

    /* execute commands */
    int ret = recovery_command_safe(command, argc, argv, upload, size, reply, reply_cap, opaque);

    /* cleanup */
    for(int i = 0; argv[i] != NULL; i++)
    {
        free(argv[i]);
    }
    free(argv);

    return ret;
}

void eboot_recovery_mode_run(struct e64_boot_info *info,
                             struct eboot_info *eboot_info,
                             elf_symtab_t *symtab)
{
    /* reserve half of free DRAM for USB uploads so ramdisk + kernel fit alongside it */
    size_t upload_capacity = (malloc_max_aligned(EMEX64_PAGE_SIZE) / 2) & ~(size_t)(EMEX64_PAGE_SIZE - 1);
    void *upload_buf = memalign(EMEX64_PAGE_SIZE, upload_capacity);
    if(upload_buf == NULL)
    {
        printf("[%T] out of memory for recovery upload buffer\n");
        return;
    }

    /*
     * incase the SRNM is zeroed this unlocks
     * factory commands to program system
     * configuration.
     */
    bool factory_mode = false;
    {
        uint64_t srnm_a = mmio_read64(EMEX64_SYSCFG_WCFG_REG_SRNM);
        uint64_t srnm_b = mmio_read64(EMEX64_SYSCFG_WCFG_REG_SRNM + 0x08);
        if(srnm_a == 0x0 && srnm_b == 0x0)
        {
            /* factory mode */
            factory_mode = true;
        }
    }

    struct recovery_context ctx = {
        .info = info,
        .einfo = eboot_info,
        .symtab = symtab,
        .upload_buf = upload_buf,
        .factory_mode = factory_mode,
    };

    verbosef("[%T] upload buffer: %p (capacity=%llu)\n", upload_buf, (unsigned long long)upload_capacity);

    /* zero out cmdline before doing anything */
    memset(info->cmdline, 0, sizeof(info->cmdline));

    udc_recovery_run((uintptr_t)upload_buf, upload_capacity, recovery_command, &ctx);
}
