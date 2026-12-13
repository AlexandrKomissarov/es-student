// libs/display/include/display/display-geometry.h
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "mif/display-mif.h"

bool display_px(const display_mif_t *display, uint16_t x, uint16_t y,
                display_mif_color_t rgb);

bool display_line(const display_mif_t *display, uint16_t x1, uint16_t y1,
                  uint16_t x2, uint16_t y2, display_mif_color_t rgb);

bool display_rect(const display_mif_t *display, uint16_t x, uint16_t y,
                  uint16_t width, uint16_t height, display_mif_color_t rgb);

bool display_frect(const display_mif_t *display, uint16_t x, uint16_t y,
                   uint16_t width, uint16_t height, display_mif_color_t rgb);

