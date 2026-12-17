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
#include <fw.h>
#include <display.h>
#include <string.h>
#include <gui.h>
#include <logo.h>

struct put_sink gui_sink = {
    .fn = gui_putc,
    .always = false,
};

extern unsigned char iso_font[256 * 16];

/* shall later be heap allocated memory */
static uint8_t logo_storage[LOGO_STORAGE_SIZE];

gui_t gui = { 0 };
gui_logo_t gui_logo = { 0 };

static uint32_t utf8_cp;
static uint32_t utf8_min;
static uint8_t utf8_rem;

static int __gui_is_logo(uint8_t pixel)
{
    return pixel != COLOR_BACK && pixel != gui.color;
}

static uint8_t __gui_logo_at(uint64_t x,
                             uint64_t y)
{
    if(gui_logo.pixels == 0 || x < gui_logo.x0 || x >= gui_logo.x1 || y < gui_logo.y0 || y >= gui_logo.y1)
    {
        return 0;
    }
    return gui_logo.pixels[(y - gui_logo.y0 + gui_logo.sy) * gui_logo.width + (x - gui_logo.x0 + gui_logo.sx)];
}

static uint8_t __gui_compose(int text,
                             uint8_t under)
{
    if(under != 0)
    {
        return text ? COLOR_BACK : under;
    }
    return text ? gui.color : COLOR_BACK;
}

static int __gui_is_text(uint8_t pixel,
                         uint8_t under)
{
    return under != 0 ? pixel == COLOR_BACK : pixel == gui.color;
}

static uint32_t __gui_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void __gui_scroll(void)
{
    uint8_t *fb = NULL;
    memcpy((void *)&fb, (void *)&gui.fb, sizeof(uint8_t *));
    uint64_t rows = gui.height - LINE_HEIGHT;
    uint64_t stride = gui.stride;

    if(gui_logo.pixels == NULL)
    {
        memmove(fb, fb + LINE_HEIGHT * stride, rows * stride);
        memset(fb + rows * stride, COLOR_BACK, LINE_HEIGHT * stride);
        return;
    }

    for(uint64_t y = 0; y < gui.height; y++)
    {
        uint8_t *to = fb + y * stride;
        bool has_from = y < rows;
        uint8_t *from = has_from ? to + LINE_HEIGHT * stride : NULL;

        bool near_logo = (y >= gui_logo.y0 && y < gui_logo.y1) || (y + LINE_HEIGHT >= gui_logo.y0 && y + LINE_HEIGHT < gui_logo.y1);
        if(!near_logo)
        {
            if(has_from)
            {
                memmove(to, from, gui.width);
            }
            else
            {
                memset(to, COLOR_BACK, gui.width);
            }

            continue;
        }

        if(has_from)
        {
            memmove(to, from, gui_logo.x0);
            memmove(to + gui_logo.x1, from + gui_logo.x1, gui.width - gui_logo.x1);
        }
        else
        {
            memset(to, COLOR_BACK, gui_logo.x0);
            memset(to + gui_logo.x1, COLOR_BACK, gui.width - gui_logo.x1);
        }

        for(uint64_t x = gui_logo.x0; x < gui_logo.x1; x++)
        {
            int text = has_from ? __gui_is_text(from[x], __gui_logo_at(x, y + LINE_HEIGHT)) : 0;
            to[x] = __gui_compose(text, __gui_logo_at(x, y));
        }
    }
}

static void __gui_draw_glyph(unsigned char c,
                             uint64_t x,
                             uint64_t y)
{
    const uint8_t *glyph = &iso_font[c * GLYPH_BYTES];
    for(uint64_t row = 0; row < GLYPH_BYTES && y + row < gui.height; row++)
    {
        volatile uint8_t *line = gui.fb + (y + row) * gui.stride;
        for(uint64_t col = 0; col < GLYPH_WIDTH && x + col < gui.width; col++)
        {
            uint8_t under = line[x + col];
            if((glyph[row] >> col) & 1)
            {
                line[x + col] = __gui_is_logo(under) ? COLOR_BACK : gui.color;
            }
            else if(!__gui_is_logo(under))
            {
                line[x + col] = COLOR_BACK;
            }
        }
    }
}

static void __gui_put_char(unsigned char ch)
{
    if((gui.column + 1) * GLYPH_WIDTH + MARGIN > gui.width)
    {
        gui_putc('\n');
    }

    uint64_t x = gui.column * GLYPH_WIDTH + MARGIN;
    uint64_t y = gui.line * LINE_HEIGHT + MARGIN;
    gui.column++;
    __gui_draw_glyph(ch, x, y);
}

static void __gui_put_codepoint(uint32_t cp)
{
    if(cp == 0xFE0E || cp == 0xFE0F || cp == 0x200D)
    {
        return;
    }

    if(cp == 0x1F525)
    {
        __gui_put_char('F');
    }
    else if(cp == 0x1F338)
    {
        __gui_put_char('B');
    }
    else if(cp < 0x80)
    {
        __gui_put_char((unsigned char)cp);
    }
    else
    {
        __gui_put_char('?');
    }
}

void gui_putc(int c)
{
    unsigned char ch = (unsigned char)c;
    if(gui.fb == 0 || ch == 0)
    {
        return;
    }

    if(ch < 0x80)
    {
        if(utf8_rem != 0)
        {
            utf8_rem = 0;
            __gui_put_char('?');
        }

        if(ch == '\n')
        {
            while((gui.column + 1) * GLYPH_WIDTH + MARGIN <= gui.width)
            {
                uint64_t x = gui.column * GLYPH_WIDTH + MARGIN;
                uint64_t y = gui.line * LINE_HEIGHT + MARGIN;
                gui.column++;
                __gui_draw_glyph(' ', x, y);
            }
            gui.column = 0;
            if(gui.line + 1 >= gui.height / LINE_HEIGHT)
            {
                __gui_scroll();
            }
            else
            {
                gui.line++;
            }
            return;
        }
        if(ch == '\r')
        {
            gui.column = 0;
            return;
        }

        __gui_put_char(ch);
        return;
    }

    if((ch & 0xC0) == 0x80)
    {
        if(utf8_rem == 0)
        {
            __gui_put_char('?');
            return;
        }
        utf8_cp = (utf8_cp << 6) | (uint32_t)(ch & 0x3F);
        if(--utf8_rem == 0)
        {
            uint32_t cp = utf8_cp;
            if(cp < utf8_min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
            {
                cp = '?';
            }
            __gui_put_codepoint(cp);
        }
        return;
    }

    if(utf8_rem != 0)
    {
        utf8_rem = 0;
        __gui_put_char('?');
    }

    if((ch & 0xE0) == 0xC0)
    {
        utf8_cp = (uint32_t)(ch & 0x1F);
        utf8_min = 0x80;
        utf8_rem = 1;
    }
    else if((ch & 0xF0) == 0xE0)
    {
        utf8_cp = (uint32_t)(ch & 0x0F);
        utf8_min = 0x800;
        utf8_rem = 2;
    }
    else if((ch & 0xF8) == 0xF0)
    {
        utf8_cp = (uint32_t)(ch & 0x07);
        utf8_min = 0x10000;
        utf8_rem = 3;
    }
    else
    {
        __gui_put_char('?');
    }
}

static void __gui_palette_set(int entry,
                              uint32_t rgb)
{
    if(gui.gpu == 0)
    {
        return;
    }
    /*
     * for white mode:
     *
     * rgb ^= 0xFFFFFF;
     */
    rgb ^= 0x000000;
    *(volatile uint64_t *)(gui.gpu + GPU_PALETTE + (uint64_t)entry * 8) = rgb;
}

const char *gui_draw_logo(const uint8_t *data,
                          size_t size)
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
    uint64_t width = __gui_le32(data + 8);
    uint64_t height = __gui_le32(data + 12);
    uint64_t colors = __gui_le32(data + 16);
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
        __gui_palette_set((int)k + 1, ((uint32_t)palette[k * 3] << 16) | ((uint32_t)palette[k * 3 + 1] << 8) | palette[k * 3 + 2]);
    }

    uint64_t x0 = width < gui.width ? (gui.width - width) / 2 : 0;
    uint64_t y0 = height < gui.height ? (gui.height - height) / 2 : 0;
    uint64_t sx = width > gui.width ? (width - gui.width) / 2 : 0;
    uint64_t sy = height > gui.height ? (height - gui.height) / 2 : 0;

    memcpy(logo_storage, pixels, width * height);
    gui_logo.pixels = logo_storage;
    gui_logo.width = width;
    gui_logo.x0 = x0;
    gui_logo.y0 = y0;
    gui_logo.sx = sx;
    gui_logo.sy = sy;
    gui_logo.x1 = x0 + (width - sx < gui.width - x0 ? width - sx : gui.width - x0);
    gui_logo.y1 = y0 + (height - sy < gui.height - y0 ? height - sy : gui.height - y0);

    for(uint64_t y = gui_logo.y0; y < gui_logo.y1; y++)
    {
        volatile uint8_t *line = gui.fb + y * gui.stride;
        for(uint64_t x = gui_logo.x0; x < gui_logo.x1; x++)
        {
            uint8_t under = __gui_logo_at(x, y);
            if(under != 0)
            {
                line[x] = __gui_compose(line[x] == gui.color, under);
            }
        }
    }
    return 0;
}

bool gui_init_with_header(struct e64_boot_info *info)
{
    if(info->fb_base != 0)
    {
        if(info->fb_format != 1)
        {
            printf("[%T:GUI] error: framebuffer format is not the one expected\n");
            return false;
        }
        if(info->fb_height < LINE_HEIGHT)
        {
            printf("[%T:GUI] error: framebuffer is to small\n");
            return false;
        }

        /* preparing GUI */
        gui.fb = (volatile uint8_t *)info->fb_base;
        gui.width = info->fb_width;
        gui.height = info->fb_height;
        gui.stride = info->fb_stride;
        gui.gpu = info->gpu_regs;
        gui.column = 0;
        gui.line = info->screen_y > MARGIN ? (info->screen_y - MARGIN) / LINE_HEIGHT : 0;
        gui.color = 0xFF;
        utf8_cp = 0;
        utf8_min = 0;
        utf8_rem = 0;

        /* processing GUI */
        uint64_t above = gui.line * LINE_HEIGHT + MARGIN;
        if(above > gui.height)
        {
            above = gui.height;
        }
        for(uint64_t i = above * gui.stride; i-- > 0;)
        {
            if(gui.fb[i] != COLOR_BACK)
            {
                gui.color = gui.fb[i];
                break;
            }
        }

        while(gui.line >= gui.height / LINE_HEIGHT)
        {
            __gui_scroll();
            gui.line--;
        }
    }
    else if(display_init())
    {
        if(gui.fb == NULL)
        {
            printf("[%T:GUI] error: no frame buffer base was provided by SecureROM\n");
            return false;
        }
        if(gui.height < LINE_HEIGHT)
        {
            printf("[%T:GUI] error: framebuffer is to small\n");
            return false;
        }

        /* preparing GUI */
        gui.column = 0;
        gui.line = 0;
        gui.color = 0xFF;
        utf8_cp = 0;
        utf8_min = 0;
        utf8_rem = 0;
    }
    else
    {
        return false;
    }

    for(int i = 0; i < 256; i++)
    {
        __gui_palette_set(i, (uint32_t)i * 0x010101);
    }

    return true;
}

bool gui_set_bgcolor(uint8_t r,
                     uint8_t g,
                     uint8_t b)
{
    if(gui.fb == NULL || gui.gpu == 0)
    {
        return false;
    }
    uint32_t rgb = ((uint32_t)r << 16) | ((uint32_t)g << 8)  | (uint32_t)b;
    __gui_palette_set(COLOR_BACK, rgb);
    return true;
}
