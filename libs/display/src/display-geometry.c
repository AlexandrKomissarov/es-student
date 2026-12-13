// libs/display/src/display-geometry.c
#include "display/display-geometry.h"
#include "display/display.h"

bool display_frect(const display_mif_t *display, uint16_t x, uint16_t y,
                   uint16_t width, uint16_t height, display_mif_color_t rgb)
{
    if (!display_contains(display, x, y, width, height))
        return false;

    return display->fill(display->context, x, y, width, height, rgb);
}

bool display_px(const display_mif_t *display, uint16_t x, uint16_t y,
                display_mif_color_t rgb)
{
    if (!display_contains(display, x, y, 1, 1))
        return false;

    return display->fill(display->context, x, y, 1, 1, rgb);
}

bool display_line(const display_mif_t *display, uint16_t x1, uint16_t y1,
                  uint16_t x2, uint16_t y2, display_mif_color_t rgb)
{
    if (!display_contains(display, x1, y1, 1, 1) ||
        !display_contains(display, x2, y2, 1, 1))
        return false;

    // алгоритм Брезенхэма: оба конца отрезка входят в фигуру
    int32_t x = x1;
    int32_t y = y1;
    const int32_t dx = (int32_t)x2 - (int32_t)x1;
    const int32_t dy = (int32_t)y2 - (int32_t)y1;
    const int32_t step_x = dx >= 0 ? 1 : -1;
    const int32_t step_y = dy >= 0 ? 1 : -1;
    const int32_t adx = dx >= 0 ? dx : -dx;
    const int32_t ady = dy >= 0 ? dy : -dy;
    int32_t error = adx - ady;

    while (true)
    {
        if (!display->fill(display->context, (uint16_t)x, (uint16_t)y, 1, 1, rgb))
            return false;

        if (x == (int32_t)x2 && y == (int32_t)y2)
            break;

        const int32_t error2 = error * 2;
        if (error2 > -ady)
        {
            error -= ady;
            x += step_x;
        }
        if (error2 < adx)
        {
            error += adx;
            y += step_y;
        }
    }

    return true;
}

bool display_rect(const display_mif_t *display, uint16_t x, uint16_t y,
                  uint16_t width, uint16_t height, display_mif_color_t rgb)
{
    if (!display_contains(display, x, y, width, height))
        return false;

    if (width == 1 && height == 1)
        return display_frect(display, x, y, 1, 1, rgb);
    if (width == 1)
        return display_frect(display, x, y, 1, height, rgb);
    if (height == 1)
        return display_frect(display, x, y, width, 1, rgb);

    if (!display_frect(display, x, y, width, 1, rgb))
        return false;
    if (!display_frect(display, x, (uint16_t)(y + height - 1), width, 1, rgb))
        return false;
    if (!display_frect(display, x, (uint16_t)(y + 1), 1, (uint16_t)(height - 2), rgb))
        return false;
    if (!display_frect(display, (uint16_t)(x + width - 1), (uint16_t)(y + 1),
                       1, (uint16_t)(height - 2), rgb))
        return false;

    return true;
}
