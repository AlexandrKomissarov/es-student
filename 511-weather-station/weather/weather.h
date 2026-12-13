// 511-display/weather/weather.h
#pragma once

#include "bme280-driver.h"

#include <stdint.h>

typedef struct
{
    int32_t temperature_deci_c;
    uint32_t pressure_mm_hg;
    uint32_t humidity_deci_pct;
} weather_sample_t;

typedef struct
{
    bme280_t *bme280;
    weather_sample_t sample;
    bool available;
} weather_t;

void weather_init(weather_t *weather, bme280_t *bme280);
void weather_update(weather_t *weather);
const weather_sample_t *weather_sample(const weather_t *weather);
