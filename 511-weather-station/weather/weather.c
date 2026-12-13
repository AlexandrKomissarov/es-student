// 511-display/weather/weather.c
#include "weather/weather.h"

#include "bme280-driver.h"

static weather_sample_t to_weather_sample(const bme280_sample_t *raw)
{
    bool negative = raw->temperature_centi_c < 0;
    uint32_t centi = (uint32_t)raw->temperature_centi_c;
    uint32_t deci = ((negative ? 0u - centi : centi) + 5u) / 10u;

    return (weather_sample_t){
        .temperature_deci_c = negative ? -(int32_t)deci : (int32_t)deci,
        .pressure_mm_hg = (raw->pressure_pa * 1000u + 66661u) / 133322u,
        .humidity_deci_pct = raw->humidity_milli_pct / 100u + (raw->humidity_milli_pct % 100u >= 50u),
    };
}

void weather_init(weather_t *weather, bme280_t *bme280)
{
    if (weather == NULL)
        return;

    weather->bme280 = bme280;
    weather->sample = (weather_sample_t){0};
    weather->available = false;
}

void weather_update(weather_t *weather)
{
    if (weather == NULL || weather->bme280 == NULL)
        return;

    if (!weather->available && bme280_init(weather->bme280) != BME280_OK)
    {
        weather->available = false;
        return;
    }

    bme280_sample_t raw;
    if (bme280_measure(weather->bme280, &raw) == BME280_OK)
    {
        weather->sample = to_weather_sample(&raw);
        weather->available = true;
    }
    else
    {
        weather->available = false;
    }
}

const weather_sample_t *weather_sample(const weather_t *weather)
{
    return weather != NULL && weather->available ? &weather->sample : NULL;
}
