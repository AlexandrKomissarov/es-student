// 511-display/middleware/middleware.c
#include "middleware.h"

static middleware_t middleware = {0};

middleware_t *middleware_init(pif_t *pif)
{
    ili9341_init(&middleware.ili9341, &middleware.display, &pif->spi, &pif->cs, &pif->dc,
                 &pif->reset, &pif->backlight, &pif->time);
    ili9341_start(&middleware.ili9341);

    middleware.bme280 = (bme280_t){0};
    middleware.bme280.interface = pif->i2c.context;
    middleware.bme280.read = pif->i2c.read;
    middleware.bme280.write = pif->i2c.write;
    middleware.bme280.time_us = pif->time_us;
    middleware.bme280.log = NULL;

    return &middleware;
}
