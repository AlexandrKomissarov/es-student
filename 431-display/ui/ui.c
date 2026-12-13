// 431-display/ui/ui.c
#include "ui/ui.h"
#include "display/display-geometry.h"
#include "display/display-text.h"

#include <stddef.h>

bool ui_bands(const display_mif_t *display)
{
    const uint16_t width = display->width;
    const uint16_t height = display->height;
    const uint16_t band = (uint16_t)(width / 3);

    if (!display_frect(display, 0, 0, band, height, 0xFF0000))
        return false;
    if (!display_frect(display, band, 0, band, height, 0x00FF00))
        return false;
    if (!display_frect(display, (uint16_t)(band * 2), 0,
                       (uint16_t)(width - band * 2), height, 0x0000FF))
        return false;

    return true;
}

bool ui_es(const display_mif_t *display)
{
    if (display == NULL)
        return false;

    display_frect(display, 24, 110, 192, 102, 0x000000);

    disp_text(display, 74, 122, 0xFFFFFF, 0x000000, "es.ant-lab.ru");
    disp_text(display, 46, 151, 0xFFFFFF, 0x000000, "Встраиваемые системы:");
    disp_text(display, 46, 168, 0xFFFFFF, 0x000000, "от первого знакомства");
    disp_text(display, 53, 185, 0xFFFFFF, 0x000000, "до готового прибора");

    return true;
}
