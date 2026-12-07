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

#include <EmexToolchain/Boot/e64boot.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <fw.h>
#include <config.h>
#include <logo.h>
#include <loader/loader.h>
#include <loader/image.h>
#include <loader/img4.h>
#include <loader/elfreloc.h>
#include <io/udc.h>
#include <io/disk.h>
#include <io/uart.h>
#include <io/pcie.h>
#include <io/blk.h>
#include <io/nvme.h>
#include <io/sata.h>
#include <io/usb.h>
#include <fs/fat.h>
#include <export.h>
#include <build_version.h>
#include <interrupt.h>
#include <display.h>
#include <put.h>
#include <nvram.h>
#include <string.h>
#include <stdio.h>
#include <boot/header.h>
#include <crypto/shake256.h>
#include <boot/boot_args_policy.h>

#define LINE_HEIGHT         16
#define MARGIN              2
#define GLYPH_WIDTH         8
#define GLYPH_BYTES         16

#define COLOR_BACK          0
#define GPU_PALETTE         0x1000

#define GUI_LINE_HEIGHT     16
#define GUI_MARGIN          2

extern unsigned short gui_line, gui_column;

#if !__SecureROM__
void gui_putc(int c);
#endif /* !__SecureROM__ */

#if __eBoot__ || __eBEC__

static uint8_t logo_storage[LOGO_STORAGE_SIZE];

extern unsigned char iso_font[256 * 16];

static struct {
    volatile uint8_t *fb;
    uint64_t width;
    uint64_t height;
    uint64_t stride;
    uint64_t line;
    uint64_t column;
    uint8_t color;
    uint64_t gpu;
} screen;

static struct {
    const uint8_t *pixels;
    uint64_t width;
    uint64_t x0, y0;
    uint64_t x1, y1;
    uint64_t sx, sy;
} logo;

static int is_logo(uint8_t pixel)
{
    return pixel != COLOR_BACK && pixel != screen.color;
}

static uint8_t logo_at(uint64_t x,
                       uint64_t y)
{
    if(logo.pixels == 0 || x < logo.x0 || x >= logo.x1 || y < logo.y0 || y >= logo.y1)
    {
        return 0;
    }
    return logo.pixels[(y - logo.y0 + logo.sy) * logo.width + (x - logo.x0 + logo.sx)];
}

static uint8_t compose(int text,
                       uint8_t under)
{
    if(under != 0)
    {
        return text ? COLOR_BACK : under;
    }
    return text ? screen.color : COLOR_BACK;
}

static int is_text(uint8_t pixel,
                   uint8_t under)
{
    return under != 0 ? pixel == COLOR_BACK : pixel == screen.color;
}

static void screen_scroll(void)
{
    uint8_t *fb = (uint8_t *)screen.fb;
    uint64_t rows = screen.height - LINE_HEIGHT;
    uint64_t stride = screen.stride;

    if(logo.pixels == NULL)
    {
        memmove(fb, fb + LINE_HEIGHT * stride, rows * stride);
        memset(fb + rows * stride, COLOR_BACK, LINE_HEIGHT * stride);
        return;
    }

    for(uint64_t y = 0; y < screen.height; y++)
    {
        uint8_t *to = fb + y * stride;
        bool has_from = y < rows;
        uint8_t *from = has_from ? to + LINE_HEIGHT * stride : NULL;

        bool near_logo = (y >= logo.y0 && y < logo.y1) || (y + LINE_HEIGHT >= logo.y0 && y + LINE_HEIGHT < logo.y1);
        if(!near_logo)
        {
            if(has_from)
            {
                memmove(to, from, screen.width);
            }
            else
            {
                memset(to, COLOR_BACK, screen.width);
            }

            continue;
        }

        if(has_from)
        {
            memmove(to, from, logo.x0);
            memmove(to + logo.x1, from + logo.x1, screen.width - logo.x1);
        }
        else
        {
            memset(to, COLOR_BACK, logo.x0);
            memset(to + logo.x1, COLOR_BACK, screen.width - logo.x1);
        }

        for(uint64_t x = logo.x0; x < logo.x1; x++)
        {
            int text = has_from ? is_text(from[x], logo_at(x, y + LINE_HEIGHT)) : 0;
            to[x] = compose(text, logo_at(x, y));
        }
    }
}

static void screen_draw_glyph(unsigned char c,
                              uint64_t x,
                              uint64_t y)
{
    const uint8_t *glyph = &iso_font[c * GLYPH_BYTES];
    for(uint64_t row = 0; row < GLYPH_BYTES && y + row < screen.height; row++)
    {
        volatile uint8_t *line = screen.fb + (y + row) * screen.stride;
        for(uint64_t col = 0; col < GLYPH_WIDTH && x + col < screen.width; col++)
        {
            uint8_t under = line[x + col];
            if((glyph[row] >> col) & 1)
            {
                line[x + col] = is_logo(under) ? COLOR_BACK : screen.color;
            }
            else if(!is_logo(under))
            {
                line[x + col] = COLOR_BACK;
            }
        }
    }
}

static void screen_putc(int c)
{
    unsigned char ch = (unsigned char)c;
    if(screen.fb == 0 || ch == 0)
    {
        return;
    }

    if(ch == '\n')
    {
        while((screen.column + 1) * GLYPH_WIDTH + MARGIN <= screen.width)
        {
            uint64_t x = screen.column * GLYPH_WIDTH + MARGIN;
            uint64_t y = screen.line * LINE_HEIGHT + MARGIN;
            screen.column++;
            screen_draw_glyph(' ', x, y);
        }
        screen.column = 0;
        if(screen.line + 1 >= screen.height / LINE_HEIGHT)
        {
            screen_scroll();
        }
        else
        {
            screen.line++;
        }
        return;
    }
    if(ch == '\r')
    {
        screen.column = 0;
        return;
    }

    /* the next glyph would not fit, wrap */
    if((screen.column + 1) * GLYPH_WIDTH + MARGIN > screen.width)
    {
        screen_putc('\n');
    }

    uint64_t x = screen.column * GLYPH_WIDTH + MARGIN;
    uint64_t y = screen.line * LINE_HEIGHT + MARGIN;
    screen.column++;
    screen_draw_glyph(ch, x, y);
}

static void palette_set(int entry,
                        uint32_t rgb)
{
    if(screen.gpu == 0)
    {
        return;
    }
    /*
     * for white mode:
     *
     * rgb ^= 0xFFFFFF;
     */
    rgb ^= 0x000000;
    *(volatile uint64_t *)(screen.gpu + GPU_PALETTE + (uint64_t)entry * 8) = rgb;
}

static bool screen_init(struct e64_boot_info *info)
{
    if(info->fb_base == 0)
    {
        printf("[" __target_label__ "] error: no frame buffer base was provided by SecureROM\n");
        return false;
    }
    if(info->fb_format != 1)
    {
        printf("[" __target_label__ "] error: framebuffer format is not the one expected\n");
        return false;
    }
    if(info->fb_height < LINE_HEIGHT)
    {
        printf("[" __target_label__ "] error: framebuffer is to small\n");
        return false;
    }

    screen.fb = (volatile uint8_t *)info->fb_base;
    screen.width = info->fb_width;
    screen.height = info->fb_height;
    screen.stride = info->fb_stride;
    screen.gpu = info->gpu_regs;
    screen.column = 0;

    screen.line = info->screen_y > MARGIN ? (info->screen_y - MARGIN) / LINE_HEIGHT : 0;

    screen.color = 0xFF;
    uint64_t above = screen.line * LINE_HEIGHT + MARGIN;
    if(above > screen.height)
    {
        above = screen.height;
    }
    for(uint64_t i = above * screen.stride; i-- > 0;)
    {
        if(screen.fb[i] != COLOR_BACK)
        {
            screen.color = screen.fb[i];
            break;
        }
    }

    while(screen.line >= screen.height / LINE_HEIGHT)
    {
        screen_scroll();
        screen.line--;
    }

    for(int i = 0; i < 256; i++)
    {
        palette_set(i, (uint32_t)i * 0x010101);
    }
    return true;
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static const char *draw_logo(const uint8_t *data, size_t size)
{
    if(size < LOGO_HEADER_SIZE)
    {
        return "is too short";
    }
    for(int i = 0; i < 8; i++)
    {
        if(data[i] != (uint8_t)LOGO_MAGIC[i])
        {
            return "is no logo";
        }
    }
    uint64_t width = le32(data + 8);
    uint64_t height = le32(data + 12);
    uint64_t colors = le32(data + 16);
    if(width == 0 || height == 0 || width > LOGO_MAX_SIDE || height > LOGO_MAX_SIDE ||
       colors == 0 || colors > LOGO_MAX_COLORS || size != LOGO_HEADER_SIZE + colors * 3 + width * height)
    {
        return "is a logo with a wrong size";
    }

    const uint8_t *palette = data + LOGO_HEADER_SIZE;
    const uint8_t *pixels = palette + colors * 3;
    for(uint64_t i = 0; i < width * height; i++)
    {
        if(pixels[i] > colors)
        {
            return "uses a color it does not have";
        }
    }
    for(uint64_t k = 0; k < colors; k++)
    {
        palette_set((int)k + 1, ((uint32_t)palette[k * 3] << 16) | ((uint32_t)palette[k * 3 + 1] << 8) | palette[k * 3 + 2]);
    }

    uint64_t x0 = width < screen.width ? (screen.width - width) / 2 : 0;
    uint64_t y0 = height < screen.height ? (screen.height - height) / 2 : 0;
    uint64_t sx = width > screen.width ? (width - screen.width) / 2 : 0;
    uint64_t sy = height > screen.height ? (height - screen.height) / 2 : 0;

    memcpy(logo_storage, pixels, width * height);
    logo.pixels = logo_storage;
    logo.width = width;
    logo.x0 = x0;
    logo.y0 = y0;
    logo.sx = sx;
    logo.sy = sy;
    logo.x1 = x0 + (width - sx < screen.width - x0 ? width - sx : screen.width - x0);
    logo.y1 = y0 + (height - sy < screen.height - y0 ? height - sy : screen.height - y0);

    for(uint64_t y = logo.y0; y < logo.y1; y++)
    {
        volatile uint8_t *line = screen.fb + y * screen.stride;
        for(uint64_t x = logo.x0; x < logo.x1; x++)
        {
            uint8_t under = logo_at(x, y);
            if(under != 0)
            {
                line[x] = compose(line[x] == screen.color, under);
            }
        }
    }
    return 0;
}

#endif /* __eBoot__ || __eBEC__ */

#if !__SecureROM__

extern const uint64_t __rela_dyn_start[] __attribute__((visibility("hidden")));
extern const uint64_t __rela_dyn_end[] __attribute__((visibility("hidden")));
extern const uint64_t __eboot_end[] __attribute__((visibility("hidden")));
void _start(void);

static void relocate_self(void)
{
    uint64_t base = (uint64_t)(uintptr_t)_start;
    for(const uint64_t *r = __rela_dyn_start; r + 3 <= __rela_dyn_end; r += 3)
    {
        if((r[1] & 0xFFFFFFFF) == 10)   /* R_EMEX64_RELATIVE */
        {
            *(volatile uint64_t *)(base + r[0]) = base + r[2];
        }
    }
}

#endif /* !__SecureROM__ */

#if __eBoot__ || __eBEC__

static void img4_handoff(struct eboot_info *einfo,
                         const struct img4_image *image,
                         bool keep_install)
{
    if(einfo->version < 2)
    {
        return;
    }

    einfo->im4m_flags = EBOOT_IM4M_CURRENT | (keep_install ? (einfo->im4m_flags & EBOOT_IM4M_INSTALL) : 0);
    einfo->img4_ecid = img4_this_device.ecid;
    einfo->img4_epoch = img4_this_device.epoch;
    einfo->img4_chip = img4_this_device.chip;
    einfo->img4_board = img4_this_device.board;
    memcpy(einfo->img4_nonce_hash, img4_this_device.nonce_hash, 64);
    memcpy(einfo->im4m_digest, image->im4m_digest, 64);
    if(!(einfo->im4m_flags & EBOOT_IM4M_INSTALL))
    {
        memset(einfo->install_im4m_digest, 0, 64);
    }
}

#if __eBEC__

struct recovery_context {
    struct e64_boot_info *info;
    struct eboot_info *einfo;
    elf_symtab_t *symtab;
    uint64_t load_cursor;
    uint64_t mem_limit;
    uint64_t ramdisk_base;
    uint64_t ramdisk_size;
    uint8_t im4m_digest[IMG4_DIGEST_SIZE];
};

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

        size_t length = args - start;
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

static int recovery_command(const char *command,
                            const uint8_t *upload,
                            size_t size,
                            char *reply,
                            size_t reply_cap,
                            void *opaque)
{
    verbosef("[" __target_label__ "] command='%s', size=%llu\n", command, (unsigned long long)size);

    if(strncmp(command, "boot-args", 9) == 0 && (command[9] == ' ' || command[9] == '\0'))
    {
        struct recovery_context *ctx = opaque;

        if(ctx == NULL || ctx->info == NULL)
        {
            return -1;
        }

        const char *args = command + 9;

        if(!boot_args_allowed(args))
        {
            printf("[" __target_label__ "] unauthorized boot arguments rejected\n");
            return -1;
        }

        while(*args == ' ')
        {
            args++;
        }

        size_t args_len = strlen(args);

        if(args_len >= sizeof(ctx->info->cmdline))
        {
            printf("[" __target_label__ "] boot arguments too long\n");
            return -1;
        }

        memset(ctx->info->cmdline, 0, sizeof(ctx->info->cmdline));
        memcpy(ctx->info->cmdline, args, args_len);

        verbosef("[" __target_label__ "] boot-args: '%s'\n", ctx->info->cmdline);

        return 0;
    }
    else if(strcmp(command, "setpicture 0") == 0)
    {
        if(upload == NULL || size == 0)
        {
            printf("[" __target_label__ "] no image uploaded\n");
            return -1;
        }

        struct img4_image image;
        int err = img4_verify(upload, size, "logo", &img4_root_master, &img4_this_device, &image, true);

        if(err != IMG4_OK)
        {
            printf("[" __target_label__ "] logo rejected: %s\n", img4_error(err));
            return -1;
        }
        verbosef("[" __target_label__ "] logo signature valid\n");

        const char *why = draw_logo(image.data, image.size);
        if(why != NULL)
        {
            printf("[" __target_label__ "] logo error: %s\n", why);
            return -1;
        }
        verbosef("[" __target_label__ "] logo displayed\n");
        return 0;
    }
    else if(strcmp(command, "boot-manifest") == 0)
    {
        struct recovery_context *ctx = opaque;
        struct img4_image image;
        if(!ctx || !ctx->einfo || ctx->einfo->magic != EBOOT_INFO_MAGIC || ctx->einfo->version != EBOOT_INFO_VERSION)
        {
            return -1;
        }

        ctx->einfo->im4m_flags &= ~EBOOT_IM4M_INSTALL;
        memset(ctx->einfo->install_im4m_digest, 0, 64);
        if(!upload || !size || img4_verify(upload, size, "bman", &img4_root_master, &img4_this_device, &image, true) != IMG4_OK || image.size != 64 || image.kbag_count != 0)
        {
            printf("[" __target_label__ "] install manifest authorization rejected\n");
            return -1;
        }

        memcpy(ctx->einfo->install_im4m_digest, image.data, 64);
        ctx->einfo->im4m_flags |= EBOOT_IM4M_INSTALL;
        verbosef("[" __target_label__ "] install manifest authorized\n");

        return 0;
    }
    else if(strcmp(command, "bootx") == 0)
    {
        struct recovery_context *ctx = opaque;
        if(ctx == NULL || upload == NULL || size == 0)
        {
            printf("[" __target_label__ "] no kernelcache uploaded\n");
            return -1;
        }

        struct img4_image image;
        int err = img4_verify(upload, size, EBOOT_LOADER_IMAGE_RESTOREKCACHE_TYPE, &img4_root_master, &img4_this_device, &image, true);
        if(err != IMG4_OK)
        {
            printf("[" __target_label__ "] kernelcache rejected: %s\n", img4_error(err));
            return -1;
        }

        verbosef("[" __target_label__ "] kernelcache signature valid\n");
        verbosef("[" __target_label__ "] relocating kernelcache\n");

        elf_image_t kernel_img;
        const char *missing_sym = 0;

        uint64_t kernel_load_start = ctx->load_cursor;
        const char *reloc_err = elfreloc_load_ex(image.data, image.size, &ctx->load_cursor, ctx->mem_limit, ctx->symtab, &kernel_img, &missing_sym);

        if(reloc_err != NULL)
        {
            printf("[" __target_label__ "] relocation failed: %s (%s)\n", reloc_err, missing_sym ? missing_sym : "none");
            return -1;
        }

        if(kernel_img.span == 0 || kernel_img.base < kernel_load_start ||
           kernel_img.base >= ctx->mem_limit || kernel_img.span > ctx->mem_limit - kernel_img.base ||
           kernel_img.entry < kernel_img.base || kernel_img.entry - kernel_img.base >= kernel_img.span)
        {
            printf("[" __target_label__ "] invalid kernel memory layout\n");
            return -1;
        }

        verbosef("[" __target_label__ "] kernel base: 0x%llx\n", (unsigned long long)kernel_img.base);
        verbosef("[" __target_label__ "] kernel entry: 0x%llx\n", (unsigned long long)kernel_img.entry);
        verbosef("[" __target_label__ "] kernel span: 0x%llx\n", (unsigned long long)kernel_img.span);

        elf_symtab_add_image(ctx->symtab, &kernel_img);

        ctx->info->ramdisk_base = ctx->ramdisk_base;
        ctx->info->ramdisk_size = ctx->ramdisk_size;

        if(ctx->ramdisk_size != 0)
        {
            verbosef("[" __target_label__ "] passing ramdisk at %p, size=%llu\n", (void *)(uintptr_t)ctx->ramdisk_base, (unsigned long long)ctx->ramdisk_size);
        }
    
        verbosef("[" __target_label__ "] booting kernelcache at %p\n", (void *)(uintptr_t)kernel_img.entry);
        img4_handoff(ctx->einfo, &image, true);
        udc_detach();
        fw_jump(kernel_img.entry, ctx->info, ctx->einfo);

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
        int err = img4_verify(upload, size, "rdsk", &img4_root_master, &img4_this_device, &image, true);
        if(err != IMG4_OK)
        {
            printf("[" __target_label__ "] ramdisk rejected: %s\n", img4_error(err));
            return -1;
        }

        const uint64_t ramdisk_base = 0x20000000ULL;
        const uint64_t ramdisk_limit = 0x40000000ULL;

        if(image.size == 0 ||
           image.size > ramdisk_limit - ramdisk_base)
        {
            printf("[" __target_label__ "] invalid ramdisk size\n");
            return -1;
        }

        verbosef("[" __target_label__ "] ramdisk signature valid\n");

        memmove((void *)(uintptr_t)ramdisk_base, image.data, image.size);

        ctx->ramdisk_base = ramdisk_base;
        ctx->ramdisk_size = image.size;
        ctx->mem_limit = ramdisk_base;

        verbosef("[" __target_label__ "] ramdisk loaded at %p, size=%llu\n", (void *)(uintptr_t)ctx->ramdisk_base, (unsigned long long)ctx->ramdisk_size);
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
                printf("[" __target_label__ "] unauthorized boot arguments rejected\n");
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
        return 1;
    }

    return -1;
}

#endif /* __eBEC__ */

void eboot_main(struct e64_boot_info *info,
                struct eboot_info *eboot_info)
{
    memset(__bss_start, 0, (uint64_t)__bss_end - (uint64_t)__bss_start);
    relocate_self();
    interrupt_init();
    interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, exception_handler);
    put_set(uart_putc);

    if(info == NULL || info->magic != E64BOOT_INFO_MAGIC)
    {
        printf("[" __target_label__ "] earlier stage gave no valid boot info\n");
        goto fail;
    }

    if(eboot_info == NULL || eboot_info->magic != EBOOT_INFO_MAGIC || eboot_info->version != EBOOT_INFO_VERSION)
    {
        printf("[" __target_label__ "] earlier stage gave no valid eboot info\n");
        goto fail;
    }

    /* finding ECID for crypto verification */
    img4_this_device.ecid = mmio_read64(EMEX64_CPUID_REG_ECID);
    if(img4_this_device.ecid == 0)
    {
        printf("[" __target_label__ "] ECID is null which is illegal\n");
        goto fail;
    }

    memcpy(img4_this_device.nonce_hash, eboot_info->img4_nonce_hash, IMG4_NONCE_HASH_SIZE);
    memcpy(img4_this_device.im4m_digest, eboot_info->im4m_digest, IMG4_DIGEST_SIZE);

    verbose_set(eboot_info->verbose);
    bool success = screen_init(info);
    if(success)
    {
        put_set(screen_putc);
    }
    verbosef("%s (%s)\n", EBOOT_BUILD_TAG, EBOOT_BUILD_STYLE);

    void _start(void);
    extern const char __dynsym_start[] __attribute__((visibility("hidden")));
    extern const char __dynsym_end[]   __attribute__((visibility("hidden")));
    extern const char __dynstr_start[] __attribute__((visibility("hidden")));
    extern const char __dynstr_end[]   __attribute__((visibility("hidden")));

    elf_image_t eboot_img = {
        .base         = (uint64_t)(uintptr_t)_start,
        .span         = (uint64_t)((char *)__eboot_end - (char *)_start),
        .load_bias    = (uint64_t)(uintptr_t)_start,
        .entry        = (uint64_t)(uintptr_t)_start,
        .dynsym       = __dynsym_start,
        .dynsym_count = (size_t)(__dynsym_end - __dynsym_start) / 24, /* sizeof(Elf64_Sym) */
        .dynstr       = __dynstr_start,
        .dynstr_size  = (size_t)(__dynstr_end - __dynstr_start),
    };

    elf_symtab_t symtab;
    elf_symtab_init(&symtab);
    elf_symtab_add_image(&symtab, &eboot_img);

#if __eBoot__
    /* first open the boot disk */
    static struct disk boot_disk;
    if(!loader_open_disk(info->boot_device, info->boot_port, &boot_disk))
    {
        goto fail;
    }

    static struct universal_fs_volume boot_volume;
    if(!loader_open_volume(&boot_disk, info->partition_lba, &boot_volume))
    {
        goto fail;
    }

    const uint64_t kernel_load_base = 0x01000000ULL;
    const uint64_t boot_buffer_base = 0x04000000ULL;

    uint64_t firmware_end = ((uint64_t)__eboot_end + 0x1FFF) & ~0x1FFFULL;
    uint64_t boot_buffer_end = info->memory_size;

    if(info->fb_base != 0 && info->fb_base < boot_buffer_end)
    {
        boot_buffer_end = info->fb_base;
    }

    if(firmware_end > kernel_load_base || boot_buffer_end <= boot_buffer_base)
    {
        printf("[" __target_label__ "] invalid boot memory layout\n");
        goto fail;
    }

    loader_set_cursor(boot_buffer_base);

    /* now we load the images first, they must all be valid */
    struct img4_image logo_image;
    struct img4_image kernelcache_image;


    verbosef("[" __target_label__ "] loading img4 payloads\n");
    if(loader_load_img4(&boot_volume, EBOOT_LOADER_IMAGE_LOGO_PATH, EBOOT_LOADER_IMAGE_LOGO_TYPE, &logo_image, true) != IMG4_OK ||
       loader_load_img4(&boot_volume, EBOOT_LOADER_IMAGE_KCACHE_PATH, EBOOT_LOADER_IMAGE_KCACHE_TYPE, &kernelcache_image, true) != IMG4_OK)
    {
        goto fail;
    }

    /* acting uppon loaded images */
    verbosef("[" __target_label__ "] setting up img4 payloads\n");
    if(success)
    {
        verbosef("[" __target_label__ "] showing logo\n");
        const char *why = draw_logo(logo_image.data, logo_image.size);
        if(why != 0)
        {
            printf("[" __target_label__ "] failed to show logo: '%s'\n", why);
            goto fail;
        }
    }

    verbosef("[" __target_label__ "] relocating kernelcache\n");

    uint64_t kernel_cursor = kernel_load_base;
    elf_image_t kernel_img;
    const char *missing_sym = 0;
    const char *reloc_err = elfreloc_load_ex(kernelcache_image.data, kernelcache_image.size,  &kernel_cursor, boot_buffer_base, &symtab, &kernel_img, &missing_sym);
    if(reloc_err != 0)
    {
        printf("[" __target_label__ "] failed to relocate kernelcache: %s (%s)\n", reloc_err, missing_sym);
        goto fail;
    }
    elf_symtab_add_image(&symtab, &kernel_img);

    verbosef("[" __target_label__ "] jumping to kernelcache entry\n");
    img4_handoff(eboot_info, &kernelcache_image, false);
    fw_jump(kernel_img.entry, info, eboot_info);

#elif __eBEC__
    const uint64_t kernel_load_base = 0x01000000ULL;
    const uint64_t recovery_buffer_base = 0x04000000ULL;

    uint64_t firmware_end = ((uint64_t)__eboot_end + 0x1FFF) & ~0x1FFFULL;
    uint64_t recovery_buffer_end = info->memory_size;

    if(info->fb_base != 0 && info->fb_base < recovery_buffer_end)
    {
        recovery_buffer_end = info->fb_base;
    }

    if(firmware_end > kernel_load_base || recovery_buffer_end <= recovery_buffer_base)
    {
        printf("[" __target_label__ "] invalid recovery memory layout\n");
        goto fail;
    }

    uint64_t upload_capacity = recovery_buffer_end - recovery_buffer_base;
    struct recovery_context ctx = { .info = info, .einfo = eboot_info, .symtab = &symtab, .load_cursor = kernel_load_base, .mem_limit = recovery_buffer_base };

    verbosef("[" __target_label__ "] kernel load base: 0x%llx\n", (unsigned long long)ctx.load_cursor);
    verbosef("[" __target_label__ "] upload buffer: 0x%llx\n", (unsigned long long)recovery_buffer_base);

    udc_recovery_run(recovery_buffer_base, upload_capacity, recovery_command, &ctx);
#endif /* __eBoot__ */

fail:
    for(;;)
    {
        __asm__ __volatile__("hlt");
    }
}

__attribute__((naked, section(".text.entry")))
void _start(void)
{
    __asm__ __volatile__(
        "add r2, pc, __stack_top@pcrel\n\t"
        "mov sp, r2\n\t"
        "bl eboot_main@plt");
}

#elif __LLB__ || __eBSS__

#ifndef EMEX64_MC_REG_DRAM_BASE
#define EMEX64_MC_REG_DRAM_BASE     (EMEX64_MC_BASE + 0x20)
#define EMEX64_MC_REG_DRAM_CTRL     (EMEX64_MC_BASE + 0x28)
#define EMEX64_MC_REG_DRAM_STATUS   (EMEX64_MC_BASE + 0x30)
#define EMEX64_MC_REG_DRAM_TIMING   (EMEX64_MC_BASE + 0x38)
#define EMEX64_MC_REG_DRAM_PATTERN  (EMEX64_MC_BASE + 0x40)
#define EMEX64_MC_REG_DRAM_EYE      (EMEX64_MC_BASE + 0x48)
#define EMEX64_MC_REG_DRAM_LOCK     (EMEX64_MC_BASE + 0x50)
#endif

#define MC_CTRL_PWR_EN              (1ULL << 0)
#define MC_CTRL_PLL_EN              (1ULL << 1)
#define MC_CTRL_ZQ_CAL              (1ULL << 2)
#define MC_CTRL_EYE_TRAIN           (1ULL << 3)
#define MC_CTRL_DRAM_EN             (1ULL << 4)

#define MC_STAT_PWR_OK              (1ULL << 0)
#define MC_STAT_PLL_LOCKED          (1ULL << 1)
#define MC_STAT_ZQ_DONE             (1ULL << 2)
#define MC_STAT_TRAIN_DONE          (1ULL << 3)
#define MC_STAT_READY               (1ULL << 4)
#define MC_ERR_MASK                 (0xFFULL << 8)

#define MC_TIMING_PACK(tcl, trcd, trp, tras) \
    ((uint64_t)(tcl) | ((uint64_t)(trcd) << 8) | ((uint64_t)(trp) << 16) | ((uint64_t)(tras) << 24))

static int dram_init(uint64_t *base_out,
                     uint64_t *size_out,
                     uint64_t *eye_out)
{
    uint64_t base = mmio_read64(EMEX64_MC_REG_DRAM_BASE);
    uint64_t size = mmio_read64(EMEX64_MC_REG_SIZE);
    uint64_t ctrl = 0;

    if(size == 0)
    {
        return -1;
    }

    ctrl |= MC_CTRL_PWR_EN;
    mmio_write64(EMEX64_MC_REG_DRAM_CTRL, ctrl);
    while(!(mmio_read64(EMEX64_MC_REG_DRAM_STATUS) & MC_STAT_PWR_OK)) {}

    ctrl |= MC_CTRL_PLL_EN;
    mmio_write64(EMEX64_MC_REG_DRAM_CTRL, ctrl);
    while(!(mmio_read64(EMEX64_MC_REG_DRAM_STATUS) & MC_STAT_PLL_LOCKED)) {}

    ctrl |= MC_CTRL_ZQ_CAL;
    mmio_write64(EMEX64_MC_REG_DRAM_CTRL, ctrl);
    while(!(mmio_read64(EMEX64_MC_REG_DRAM_STATUS) & MC_STAT_ZQ_DONE)) {}

    const uint64_t pattern = 0x55AA33CC0F0FF0F0ULL;
    mmio_write64(EMEX64_MC_REG_DRAM_TIMING, MC_TIMING_PACK(14, 14, 14, 32));
    mmio_write64(EMEX64_MC_REG_DRAM_PATTERN, pattern);

    ctrl |= MC_CTRL_EYE_TRAIN;
    mmio_write64(EMEX64_MC_REG_DRAM_CTRL, ctrl);

    uint64_t st;
    do
    {
        st = mmio_read64(EMEX64_MC_REG_DRAM_STATUS);
        if(st & MC_ERR_MASK)
        {
            return -2;
        }
    } while(!(st & MC_STAT_TRAIN_DONE));

    uint64_t eye = mmio_read64(EMEX64_MC_REG_DRAM_EYE);
    uint32_t expected_sig = (uint32_t)((pattern ^ (pattern >> 32)) * 0x9E3779B1U);
    if((uint32_t)eye != expected_sig)
    {
        return -3;
    }

    ctrl |= MC_CTRL_DRAM_EN;
    mmio_write64(EMEX64_MC_REG_DRAM_CTRL, ctrl);
    while(!(mmio_read64(EMEX64_MC_REG_DRAM_STATUS) & MC_STAT_READY)) {}
    mmio_write64(EMEX64_MC_REG_DRAM_LOCK, 1);

    volatile uint64_t *dram = (volatile uint64_t *)base;
    for(uint32_t bit = 0; bit < 64; bit++)
    {
        uint64_t pat = 1ULL << bit;
        dram[0] = pat;
        dram[1] = ~pat;
        if(dram[0] != pat || dram[1] != ~pat)
        {
            return -4;
        }
    }
    dram[0] = 0;
    dram[1] = 0;

    *base_out = base;
    *size_out = size;
    *eye_out = eye;
    return 0;
}

void llb_main(struct e64_boot_info *info,
              struct eboot_info *eboot_info)
{
    memset(__bss_start, 0, (uint64_t)__bss_end - (uint64_t)__bss_start);
    relocate_self();
    interrupt_init();
    interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, exception_handler);
    put_set(uart_putc);

    if(info == NULL || info->magic != E64BOOT_INFO_MAGIC)
    {
        printf("[" __target_label__ "] earlier stage gave no valid boot info\n");
        goto fail;
    }

    if(eboot_info == NULL || eboot_info->magic != EBOOT_INFO_MAGIC || eboot_info->version != EBOOT_INFO_VERSION)
    {
        printf("[" __target_label__ "] earlier stage gave no valid eboot info\n");
        goto fail;
    }

    /* finding ECID for crypto verification */
    img4_this_device.ecid = mmio_read64(EMEX64_CPUID_REG_ECID);
    if(img4_this_device.ecid == 0)
    {
        printf("[" __target_label__ "] ECID is null which is illegal\n");
        goto fail;
    }

    memcpy(img4_this_device.nonce_hash, eboot_info->img4_nonce_hash, IMG4_NONCE_HASH_SIZE);
    memcpy(img4_this_device.im4m_digest, eboot_info->im4m_digest, IMG4_DIGEST_SIZE);

    uint64_t dram_base = 0;
    uint64_t dram_size = 0;
    uint64_t dram_eye = 0;
    int dram_rc = dram_init(&dram_base, &dram_size, &dram_eye);
    if(dram_rc != 0)
    {
        printf("[" __target_label__ "] DRAM training failed (%d, status=0x%llx)\n", dram_rc, (unsigned long long)mmio_read64(EMEX64_MC_REG_DRAM_STATUS));
        goto fail;
    }

    /* hello framebuffer basically */
    bool display_is_up = display_init();
    if(display_is_up)
    {
        put_set(gui_putc);
    }

    verbose_set(eboot_info->verbose);
    verbosef(__target_label__ " (%s)\n", EBOOT_BUILD_TAG);
    verbosef("[" __target_label__ "] DRAM trained (base=0x%llx size=%llu MiB eye=0x%llx)\n", (unsigned long long)dram_base, (unsigned long long)(dram_size >> 20), (unsigned long long)dram_eye);

    /* for the eBoot stage */
    struct img4_image eboot_image;

#if __LLB__
    /* first override the base with dram_base */
    loader_set_cursor(dram_base);

    /* first open the boot disk */
    static struct disk boot_disk;
    if(!loader_open_disk(info->boot_device, info->boot_port, &boot_disk))
    {
        goto fail;
    }

    static struct universal_fs_volume boot_volume;
    if(!loader_open_volume(&boot_disk, info->partition_lba, &boot_volume))
    {
        goto fail;
    }

    verbosef("[" __target_label__ "] loading eBoot img4 payload\n");

    if(loader_load_img4(&boot_volume, EBOOT_LOADER_IMAGE_EBOOT_PATH, EBOOT_LOADER_IMAGE_EBOOT_TYPE, &eboot_image, true) != IMG4_OK)
    {
        goto fail;
    }

    verbosef("[" __target_label__ "] jumping to eBoot entry\n");

#elif __eBSS__
    verbosef("[" __target_label__ "] going back into download mode\n");

    /* DFU download mode */
    for(;;)
    {
        uint64_t dfu_load = dram_base;
        uint64_t dfu_max = dram_size;
        size_t dfu_size = 0;

        if(!udc_dfu_run(dfu_load, dfu_max, &dfu_size))
        {
            continue;
        }

        int err = img4_verify((const uint8_t *)dfu_load, dfu_size, EBOOT_LOADER_IMAGE_EBEC_TYPE, &img4_root_master, &img4_this_device, &eboot_image, true);
        if(err != IMG4_OK)
        {
            printf("[" __target_label__ "] DFU eBEC signature invalid: %s\n", img4_error(err));
            continue;
        }

        verbosef("[" __target_label__ "] jumping to eBEC entry\n");

        break;
    }
#endif /* __LLB__ */

    /* relocating eBoot to DRAM base */
    memmove((void *)dram_base, eboot_image.data, eboot_image.size);

    /* repopulate the boot info */
    info->memory_size = dram_size;
    info->image_start = dram_base;
    info->firmware_end = (uint64_t)__bss_end;
    info->image_end = dram_base + eboot_image.size;
    if(gui_fb)
    {
        info->screen_y = (uint64_t)(gui_line + (gui_column != 0)) * GUI_LINE_HEIGHT + GUI_MARGIN;
        info->fb_base = gui_fb;
        info->fb_width = gui_width;
        info->fb_height = gui_height;
        info->fb_stride = gui_width;
        info->fb_format = 1;
        info->gpu_regs = display_bar;
    }

    /* boot's into next stage hopefully */
    fw_jump(dram_base, info, eboot_info);

fail:
    for(;;)
    {
        __asm__ __volatile__("hlt");
    }
}

__attribute__((naked, section(".text.entry")))
void _start(void)
{
    __asm__ __volatile__(
        "add r2, pc, __stack_top@pcrel\n\t"
        "mov sp, r2\n\t"
        "bl llb_main@plt");
}

#elif __SecureROM__

void securerom_boot_into_next_stage(struct img4_image *next_image,
                                    struct blkdev *blk,
                                    uint8_t partition)
{
    uintptr_t exec_start = ((uint64_t)__bss_end + EMEX64_PAGE_SIZE - 1) & ~(uint64_t)(EMEX64_PAGE_SIZE - 1);

    /* moving image back to load address (forget the img4 container) */
    memmove((void *)exec_start, next_image->data, next_image->size);

    /* preparing boot header */
    struct e64_boot_info boot_info;
    char name[sizeof(boot_info.name)];
    uint64_t name_size = next_image->description_size < sizeof(name) - 1 ? next_image->description_size : sizeof(name) - 1;
    memcpy(name, next_image->description, name_size);
    name[name_size] = 0;

    memset(&boot_info, 0, sizeof(boot_info));
    boot_info.magic = E64BOOT_INFO_MAGIC;
    boot_info.version = E64BOOT_INFO_VERSION;
    boot_info.memory_size = mmio_read64(EMEX64_MC_REG_SIZE);
    boot_info.cores = (mmio_read64(EMEX64_APIC_REG_VERSION) >> 8) & 0xFF;
    boot_info.firmware_end = (uint64_t)__bss_end;
    boot_info.image_start = exec_start;
    boot_info.image_end = exec_start + next_image->size;
    memcpy(boot_info.name, name, sizeof(name));
    nvram_read_boot_args(boot_info.cmdline, sizeof(boot_info.cmdline));

    /* not universal information */
    if(blk != NULL)
    {
        boot_info.boot_device = blk->target.device;
        boot_info.boot_port = blk->target.port;
        boot_info.partition_lba = blk->target.partitions[partition].lba;
        boot_info.partition_sectors = blk->target.partitions[partition].sectors;
    }

    /* preparing eboot header */
    struct eboot_info eboot_info;
    memset(&eboot_info, 0, sizeof(eboot_info));
    eboot_info.magic = EBOOT_INFO_MAGIC;
    eboot_info.version = EBOOT_INFO_VERSION;
    memcpy(eboot_info.img4_nonce_hash, img4_this_device.nonce_hash, IMG4_NONCE_HASH_SIZE);
    memcpy(eboot_info.im4m_digest, next_image->im4m_digest, sizeof(eboot_info.im4m_digest));

    /* checking if verbose mode is enabled */
    const char *s = boot_info.cmdline;
    size_t n = sizeof(boot_info.cmdline);
    for(size_t i = 0; i < n && s[i] != 0;)
    {
        while(i < n && s[i] == ' ')
        {
            i++;
        }
        size_t start = i;
        while(i < n && s[i] != 0 && s[i] != ' ')
        {
            i++;
        }
        if(i - start == 2 && s[start] == '-' && s[start + 1] == 'v')
        {
            eboot_info.verbose = true;
        }
    }

    printf("[" __target_label__ "] jumping to 0x%lx\n", exec_start);
    fw_jump(exec_start, &boot_info, &eboot_info);
}

void securerom_main(void)
{
    interrupt_init();
    interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, exception_handler);
    put_set(uart_putc);
    verbose_set(true);  /* SecureROM shall be loud in UART */

    printf("%s\n", SECUREROM_BUILD_BANNER);
    printf("%s\n", SECUREROM_BUILD_STYLE);
    printf("%s\n", EBOOT_BUILD_TAG);

    /* finding ECID for crypto verification */
    img4_this_device.ecid = mmio_read64(EMEX64_CPUID_REG_ECID);
    if(img4_this_device.ecid == 0)
    {
        printf("[" __target_label__ "] ECID is null which is illegal\n");
        return;
    }

    /* bring PCIe controller to life */
    if(pcie_init() <= 0)
    {
        return;
    }

    /* each driver registers their block device */
    nvme_init();
    sata_init();
    usb_init();

    /*
     * calculating load address of the LLB image
     * and __bss_end is perfect for this purpose
     * since the bss section of the SecureROM
     * lives in SRAM.
     */
    uintptr_t load = ((uint64_t)__bss_end + EMEX64_PAGE_SIZE - 1) & ~(uint64_t)(EMEX64_PAGE_SIZE - 1);

    /* before doing anything we place the loader at our beloved address */
    loader_set_cursor(load);

    /* trying to boot from each block device */
    uint64_t blkc = blk_count();
    for(uint64_t i = 0; i < blkc; i++)
    {
        struct blkdev *d = blk_get(i);
        if(d == NULL)
        {
            continue;
        }

        /* finally the modern loader */
        struct disk disk;
        if(!loader_open_disk(d->target.device, d->target.port, &disk))
        {
            continue;
        }

        /* trying to boot from each partition of the block device */
        for(uint32_t i = 0; i < BLK_MAX_PARTITIONS && d->target.partitions[i].sectors > 0; i++)
        {
            /* we gotta get the LLB (LowLevelBootloader) */
            struct universal_fs_volume boot_volume;
            struct img4_image llb_image;
            if(!loader_open_volume(&disk, d->target.partitions[i].lba, &boot_volume) ||
               loader_load_img4(&boot_volume, EBOOT_LOADER_IMAGE_LLB_PATH, EBOOT_LOADER_IMAGE_LLB_TYPE, &llb_image, false) != IMG4_OK)
            {
                continue;
            }

            /* booting into LLB */
            securerom_boot_into_next_stage(&llb_image, d, i);
        }
    }

    /* ouweeeeee */
    printf("[" __target_label__ "] no bootable disk found, fallback into DFU download mode\n");

    /* initializing IMG4 personalization =3 */
    uint8_t nonce[NVRAM_NONCE_BYTES];
    uint8_t hash[IMG4_NONCE_HASH_SIZE];
    nvram_generate_nonce();
    nvram_read_nonce(nonce);
    shake256(hash, sizeof(hash), nonce, sizeof(nonce));
    memcpy(img4_this_device.nonce_hash, hash, sizeof(hash));

    /* DFU download mode */
    for(;;)
    {
        uint64_t dfu_max = fw_ram_end() - load;
        size_t dfu_size = 0;

        if(!udc_dfu_run(load, dfu_max, &dfu_size))
        {
            continue;
        }

        struct img4_image ebss_image;
        int err = img4_verify((const uint8_t *)load, dfu_size, EBOOT_LOADER_IMAGE_EBSS_TYPE, &img4_root_master, &img4_this_device, &ebss_image, false);
        if(err != IMG4_OK)
        {
            printf("[" __target_label__ "] DFU eBSS signature invalid: %s\n", img4_error(err));
            continue;
        }

        /* booting into eBSS */
        securerom_boot_into_next_stage(&ebss_image, NULL, 0);
    }
}

#endif /* !__SecureROM__ */
