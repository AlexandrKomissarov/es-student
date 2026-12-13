// 511-display/interfaces/pif.h
#pragma once

#include "pif/gpio-pif.h"
#include "pif/i2c-pif.h"
#include "pif/spi-pif.h"
#include "pif/time-pif.h"

#include <stdint.h>

typedef uint64_t (*pif_time_us_t)(void *context);

typedef struct
{
    spi_pif_t spi;
    i2c_pif_t i2c;
    gpio_pif_t cs;
    gpio_pif_t dc;
    gpio_pif_t reset;
    gpio_pif_t backlight;
    time_pif_t time;
    pif_time_us_t time_us;
} pif_t;
