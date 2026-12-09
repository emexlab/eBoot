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

#ifndef EBOOT_GUI_H
#define EBOOT_GUI_H

#include <stdint.h>
#include <stdbool.h>
#include <EmexToolchain/Boot/e64boot.h>

#define LINE_HEIGHT         16
#define MARGIN              2
#define GLYPH_WIDTH         8
#define GLYPH_BYTES         16

#define COLOR_BACK          0
#define GPU_PALETTE         0x1000

#define GUI_LINE_HEIGHT     16
#define GUI_MARGIN          2

/* only allowed to have one backing variable */
typedef struct {
    volatile uint8_t *fb;
    uint64_t width;
    uint64_t height;
    uint64_t stride;
    uint64_t line;
    uint64_t column;
    uint8_t color;
    uint64_t gpu;
} gui_t;

/* only allowed to have one backing variable */
typedef struct {
    const uint8_t *pixels;
    uint64_t width;
    uint64_t x0, y0;
    uint64_t x1, y1;
    uint64_t sx, sy;
} gui_logo_t;

extern gui_t gui;
extern gui_logo_t gui_logo;

extern uint64_t gui_fb;
extern uint16_t gui_width;
extern uint16_t gui_height;
extern uint64_t display_bar;
extern uint16_t gui_line, gui_column;

bool gui_init_with_header(struct e64_boot_info *info);
bool gui_init(void);

const char *gui_draw_logo(const uint8_t *data, size_t size);

void gui_putc(int c);

#endif /* EBOOT_GUI_H */
