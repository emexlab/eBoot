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

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <EmexToolchain/Boot/e64boot.h>
#include <fat.h>
#include <loader/image.h>
#include <loader/img4.h>
#include <loader/img4_root.h>
#include <fw.h>
#include "disk.h"
#include "logo.h"
#include "poweroff.h"
#include "elfreloc.h"
#include "export.h"
#include "printf.h"
#include <config.h>
#include <build_version.h>
#include <interrupt.h>

#define GUI_LINE_HEIGHT     16
#define GUI_MARGIN          2

extern unsigned short gui_line, gui_column;

extern char __bss_start[] __attribute__((visibility("hidden")));
extern char __bss_end[] __attribute__((visibility("hidden")));

#if !__SecureROM__

static int verbose;

EBOOT_EXPORT int has_verbose(const struct e64_boot_info *info)
{
    const char *s = info->cmdline;
    size_t n = sizeof(info->cmdline);

    if(info->version < 5)
    {
        return 0;
    }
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
            return 1;
        }
    }
    return 0;
}

#endif /* !__SecureROM__ */

#if __eBoot__

EBOOT_EXPORT void print(const char *s);

#define UART_BASE       0x0020000000008000UL
#define UART_DATA       0x00
#define UART_STATUS     0x08
#define UART_TX_EMPTY   (1 << 1)

#define LINE_HEIGHT     16
#define MARGIN          2
#define GLYPH_WIDTH     8
#define GLYPH_BYTES     16

#define COLOR_BACK      0
#define GPU_PALETTE     0x1000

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

static void uart_putc(char c)
{
    while(!(*(volatile uint64_t *)(UART_BASE + UART_STATUS) & UART_TX_EMPTY))
    {
    }
    *(volatile uint64_t *)(UART_BASE + UART_DATA) = (uint8_t)c;
}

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
    uint64_t rows = screen.height - LINE_HEIGHT;

    for(uint64_t y = 0; y < screen.height; y++)
    {
        volatile uint8_t *to = screen.fb + y * screen.stride;
        volatile uint8_t *from = to + LINE_HEIGHT * screen.stride;
        int has_from = y < rows;
        int near_logo = logo.pixels != 0 && ((y >= logo.y0 && y < logo.y1) || (y + LINE_HEIGHT >= logo.y0 && y + LINE_HEIGHT < logo.y1));

        for(uint64_t x = 0; x < screen.width; x++)
        {
            if(!near_logo || x < logo.x0 || x >= logo.x1)
            {
                to[x] = has_from ? from[x] : COLOR_BACK;
                continue;
            }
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

static void screen_putc(char c)
{
    unsigned char ch = (unsigned char)c;
    if(screen.fb == 0 || ch == 0)
    {
        return;
    }

    if(ch == '\n')
    {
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

    uint64_t x = screen.column * GLYPH_WIDTH + MARGIN;
    uint64_t y = screen.line * LINE_HEIGHT + MARGIN;
    screen.column++;
    screen_draw_glyph(ch, x, y);
}

EBOOT_EXPORT void print_number(uint64_t value)
{
    char digits[20];
    int n = 0;
    do
    {
        digits[n++] = (char)('0' + value % 10);
        value /= 10;
    } while(value != 0);

    char text[21];
    for(int i = 0; i < n; i++)
    {
        text[i] = digits[n - 1 - i];
    }

    text[n] = 0;
    print(text);
}

static void palette_set(int entry,
                        uint32_t rgb)
{
    if(screen.gpu == 0)
    {
        return;
    }
    if(verbose)
    {
        /*
         * for white mode:
         *
         * rgb ^= 0xFFFFFF;
         */
        rgb ^= 0x000000;
    }
    *(volatile uint64_t *)(screen.gpu + GPU_PALETTE + (uint64_t)entry * 8) = rgb;
}

static bool screen_init(struct e64_boot_info *info)
{
    if(info->fb_base == 0)
    {
        print("[eBoot] error: no frame buffer base was provided by the BootROM\n");
        return false;
    }
    if(info->fb_format != 1)
    {
        print("[eBoot] error: framebuffer format is not the one expected\n");
        return false;
    }
    if(info->fb_height < LINE_HEIGHT)
    {
        print("[eBoot] error: framebuffer is to small\n");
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
    if(!verbose)
    {
        for(uint64_t i = 0; i < screen.height * screen.stride; i++)
        {
            screen.fb[i] = COLOR_BACK;
        }
        screen.line = 0;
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

    logo.pixels = pixels;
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

#endif /* __eBoot__ */

#if !__SecureROM__

EBOOT_EXPORT void print(const char *s)
{
#if __eBoot__
    while(*s)
    {
        if(screen.fb != 0)
        {
            screen_putc(*s);
        }
        else
        {
            if(*s == '\n')
            {
                uart_putc('\r');
            }
            uart_putc(*s);
        }
        s++;
    }
#else
    fw_printf("%s", s);
#endif /* __eBoot__ */
}

void eboot_putc(char c)
{
    char s[2] = { c, 0 };
    print(s);
}

extern const uint64_t __rela_dyn_start[] __attribute__((visibility("hidden")));
extern const uint64_t __rela_dyn_end[] __attribute__((visibility("hidden")));
void _start(void);

static void relocate_self(void)
{
    uint64_t base = (uint64_t)(uintptr_t)_start;
    for(const uint64_t *r = __rela_dyn_start; r + 3 <= __rela_dyn_end; r += 3)
    {
        if((r[1] & 0xFFFFFFFF) == 10) /* R_EMEX64_RELATIVE */
        {
            *(volatile uint64_t *)(base + r[0]) = base + r[2];
        }
    }
}

static struct disk disk = { 0 };
static struct fat_volume esp = { 0 };

static bool eboot_open_disk(const struct e64_boot_info *info)
{
    int err;
    err = disk_open(&disk, info->boot_device, info->boot_port);
    if(err != DISK_OK)
    {
        if(verbose)
        {
            print(err == DISK_ERR_KIND ? "[eBoot] eBoot reads SATA disks only\n" : "[eBoot] the boot disk is not there\n");
        }
        return false;
    }
    err = fat_mount_at(&esp, disk_read, &disk, info->partition_lba);
    if(err != FAT_OK)
    {
        print("[eBoot] the ESP has no FAT file system\n");
        return false;
    }

    return true;
}

static uint64_t img4_load_cursor;

extern char __eboot_end[] __attribute__((visibility("hidden")));

EBOOT_EXPORT bool eboot_load_img4(const struct e64_boot_info *info,
                                  struct img4_image *image,
                                  const char *path,
                                  const char *type)
{
    int err;
    uint64_t size;
    if(img4_load_cursor == 0)
    {
        img4_load_cursor = ((uint64_t)__eboot_end + 0x1FFF) & ~0x1FFFUL;
    }
    uint64_t at = img4_load_cursor;
    uint64_t end = info->fb_base > at ? info->fb_base : info->memory_size;
    if(end <= at)
    {
        print("[eBoot] there is no memory to load img4 at '");
        print(path);
        print("\n");
        return false;
    }
    err = fat_load(&esp, path, (void *)at, end - at, &size);
    if(err != FAT_OK)
    {
        if(err != FAT_ERR_NOT_FOUND || verbose)
        {
            print(err == FAT_ERR_NOT_FOUND ? "[eBoot] no '" : "[eBoot] '");
            print(path);
            print(err == FAT_ERR_NOT_FOUND ? "' on the ESP\n" : "' could not be read\n");
            print("\n");
        }
        return false;
    }

    struct img4_root root;
    root.public_key = img4_root_public_key;
    root.subject = img4_root_subject;
    root.subject_size = sizeof(img4_root_subject);
    err = img4_verify((const uint8_t *)at, size, type, &root, &img4_this_device, image);
    if(err != IMG4_OK)
    {
        print("[eBoot] '");
        print(path);
        print("' ");
        print(img4_error(err));
        print(", not showing it\n");
        return false;
    }

    img4_load_cursor = (at + size + 0x1FFF) & ~0x1FFFUL;
    if(verbose)
    {
        print("[eBoot] loaded '");
        print(path);
        print("' (codesignature valid)\n");
    }

    return true;
}

#endif /* !__SecureROM__ */

#if __eBoot__

#define LOGO_PATH       "/emexlogo.img4"
#define LOGO_TYPE       "logo"

#define KCACHE_PATH     "/kernelcache.img4"
#define KCACHE_TYPE     "krnl"

extern const uint64_t __rela_dyn_start[] __attribute__((visibility("hidden")));
extern const uint64_t __rela_dyn_end[] __attribute__((visibility("hidden")));
void _start(void);

static void eboot_relocate(void)
{
    uint64_t base = (uint64_t)(uintptr_t)_start;
    for(const uint64_t *r = __rela_dyn_start; r + 3 <= __rela_dyn_end; r += 3)
    {
        if((r[1] & 0xFFFFFFFF) == 10) /* R_EMEX64_RELATIVE */
        {
            *(volatile uint64_t *)(base + r[0]) = base + r[2];
        }
    }
}

void eboot_main(struct e64_boot_info *info)
{
    memset(__bss_start, 0, (uint64_t)__bss_end - (uint64_t)__bss_start);
    eboot_relocate();

    if(info == 0 || info->magic != E64BOOT_INFO_MAGIC)
    {
        print("[eBoot] BootROM gave no boot info\n");
        goto fail;
    }

    verbose = has_verbose(info);
    bool success = screen_init(info);
    if(verbose)
    {
        printf("%s (%s)\n", EBOOT_BUILD_TAG, EBOOT_BUILD_STYLE);
    }

    void _start(void);
    extern const char __dynsym_start[] __attribute__((visibility("hidden")));
    extern const char __dynsym_end[]   __attribute__((visibility("hidden")));
    extern const char __dynstr_start[] __attribute__((visibility("hidden")));
    extern const char __dynstr_end[]   __attribute__((visibility("hidden")));

    elf_image_t eboot_img = {
        .base         = (uint64_t)(uintptr_t)_start,
        .span         = (uint64_t)(__eboot_end - (char *)_start),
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

    /* first open the boot disk*/
    if(!eboot_open_disk(info))
    {
        goto fail;
    }

    /* find ecid */
    img4_this_device.ecid = mmio_read64(EMEX64_CPUID_REG_ECID);

    /* now we load the images first, they must all be valid */
    struct img4_image logo_image;
    struct img4_image kernelcache_image;

    if(verbose)
    {
        print("[eBoot] loading img4 payloads\n");
    }
    if(!eboot_load_img4(info, &logo_image, LOGO_PATH, LOGO_TYPE) ||
       !eboot_load_img4(info, &kernelcache_image, KCACHE_PATH, KCACHE_TYPE))
    {
        goto fail;
    }

    /* acting uppon loaded images */
    if(verbose)
    {
        print("[eBoot] setting up img4 payloads\n");
    }
    if(success)
    {
        if(verbose)
        {
            print("[eBoot] showing logo\n");
        }
        const char *why = draw_logo(logo_image.data, logo_image.size);
        if(why != 0)
        {
            print("[eBoot] failed to show logo: '");
            print(why);
            print("'\n");
            return;
        }
    }

    if(verbose)
    {
        print("[eBoot] relocating kernelcache\n");
    }

    uint64_t entry_addr = 0;
    uint64_t mem_limit = info->fb_base > img4_load_cursor ? info->fb_base : info->memory_size;
    elf_image_t kernel_img;
    const char *missing_sym = 0;
    const char *reloc_err = elfreloc_load_ex(kernelcache_image.data, kernelcache_image.size, &img4_load_cursor, mem_limit, &symtab, &kernel_img, &missing_sym);
    if(reloc_err != 0)
    {
        print("[eBoot] failed to relocate kernelcache: ");
        print(reloc_err);
        if(missing_sym != 0)
        {
            print(" (");
            print(missing_sym);
            print(")");
        }
        print("\n");
        goto fail;
    }
    elf_symtab_add_image(&symtab, &kernel_img);

    if(verbose)
    {
        print("[eBoot] jumping to kernelcache entry\n");
    }
    void (*kernelcache_entry)(struct e64_boot_info *) = (void (*)(struct e64_boot_info *))kernel_img.entry;
    kernelcache_entry(info);

    print("[eBoot] error: returned from kernelcache entry\n");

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
        "add r1, pc, __stack_top@pcrel\n\t"
        "mov sp, r1\n\t"
        "bl eboot_main@plt");
}

#elif __LLB__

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

void llb_main(struct e64_boot_info *info)
{
    memset(__bss_start, 0, (uint64_t)__bss_end - (uint64_t)__bss_start);

    relocate_self();
    interrupt_init();
    interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, exception_handler);

    /* finding ECID for crypto verification */
    img4_this_device.ecid = mmio_read64(EMEX64_CPUID_REG_ECID);
    if(img4_this_device.ecid == 0)
    {
        fw_printf("[%T] ECID is null which is illegal\n");
        goto fail;
    }

    uint64_t dram_base = 0;
    uint64_t dram_size = 0;
    uint64_t dram_eye = 0;
    int dram_rc = dram_init(&dram_base, &dram_size, &dram_eye);
    if(dram_rc != 0)
    {
        fw_printf("[%T] DRAM training failed (%d, status=0x%llx)\n", dram_rc, (unsigned long long)mmio_read64(EMEX64_MC_REG_DRAM_STATUS));
        goto fail;
    }
    fw_printf("[%T] DRAM trained (base=0x%llx size=%llu MiB eye=0x%llx)\n", (unsigned long long)dram_base, (unsigned long long)(dram_size >> 20), (unsigned long long)dram_eye);

    /* hello framebuffer basically */
    void put_init(void);
    put_init();

    verbose = has_verbose(info);
    if(verbose)
    {
        fw_printf("%T (%s)\n", EBOOT_BUILD_TAG);
    }

    /* first open the boot disk*/
    if(!eboot_open_disk(info))
    {
        goto fail;
    }

    /* find ecid */
    img4_this_device.ecid = mmio_read64(EMEX64_CPUID_REG_ECID);

    /* repopulate the boot info */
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

    if(verbose)
    {
        fw_printf("[%T] loading eBoot img4 payload\n");
    }

    struct img4_image eboot_image;
    if(!eboot_load_img4(info, &eboot_image, EBOOT_LOADER_IMAGE_EBOOT_PATH, EBOOT_LOADER_IMAGE_EBOOT_TYPE))
    {
        goto fail;
    }

    info->screen_y = (uint64_t)(gui_line + (gui_column != 0)) * GUI_LINE_HEIGHT + GUI_MARGIN;
    memmove((void *)dram_base, eboot_image.data, eboot_image.size);
    if(verbose)
    {
        fw_printf("[%T] jumping to eBoot entry\n");
    }
    fw_jump(dram_base, info);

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
        "add r1, pc, __stack_top@pcrel\n\t"
        "mov sp, r1\n\t"
        "bl llb_main@plt");
}

#elif __SecureROM__

void securerom_main(void)
{
    interrupt_init();
    interrupt_register_handler(EMEX64_IC_IRQ_EXCEPTION, exception_handler);

    fw_printf("%s\n", SECUREROM_BUILD_BANNER);
    fw_printf("%s\n", SECUREROM_BUILD_STYLE);
    fw_printf("%s\n", EBOOT_BUILD_TAG);

    /* finding ECID for crypto verification */
    img4_this_device.ecid = mmio_read64(EMEX64_CPUID_REG_ECID);
    if(img4_this_device.ecid == 0)
    {
        fw_printf("[%T] ECID is null which is illegal\n");
        goto fail;
    }

    /* lets boot baby */
    void fw_boot_main(uint64_t load, uint64_t end);
    fw_boot_main((uint64_t)__bss_end, fw_ram_end());

fail:
    for(;;)
    {
        __asm__ __volatile__("hlt");
    }
}

#endif /* !__SecureROM__ */
