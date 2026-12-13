// 511-weather-station/api-callbacks.c
#include "api-callbacks.h"

#include "api-parser/api-parser.h"
#include "clock/clock.h"
#include "weather/weather.h"

#include <stdio.h>
#include <string.h>

static middleware_t *middleware = NULL;

void api_init(middleware_t *context)
{
    middleware = context;
}

static void command_version(void)
{
    puts("OK 511-weather-station");
}

static void command_help(void)
{
    puts("version       Имя проекта");
    puts("measure       Измерение температуры, давления и влажности");
    puts("time_set      Задать время: time_set ГГГГ-ММ-ДД ЧЧ:ММ:СС");
}

static void command_measure(void)
{
    weather_update(&middleware->weather);
    const weather_sample_t *sample = weather_sample(&middleware->weather);
    if (sample == NULL)
    {
        puts("error: sensor not ready");
        return;
    }

    const int32_t deci = sample->temperature_deci_c;
    const int32_t whole = deci / 10;
    const uint32_t tenth = (uint32_t)(deci < 0 ? -(deci % 10) : deci % 10);
    printf("OK %d.%u C, %u mm Hg, %u.%u %%RH\n", (int)whole, (unsigned)tenth,
           (unsigned)sample->pressure_mm_hg,
           (unsigned)(sample->humidity_deci_pct / 10),
           (unsigned)(sample->humidity_deci_pct % 10));
}

static void command_time_set(const command_t *command)
{
    clock_datetime_t datetime;
    if (!api_parse_datetime(command, &datetime) || !clock_set(&datetime))
    {
        puts("ERR_ARGS");
        return;
    }

    puts("OK");
}

void api_handle(const command_t *command)
{
    if (middleware == NULL || command == NULL)
        return;

    if (strcmp(command->name, "version") == 0 && command->argc == 0)
        command_version();
    else if (strcmp(command->name, "help") == 0 && command->argc == 0)
        command_help();
    else if (strcmp(command->name, "measure") == 0 && command->argc == 0)
        command_measure();
    else if (strcmp(command->name, "time_set") == 0 && command->argc == 2)
        command_time_set(command);
    else if (strcmp(command->name, "version") == 0 ||
             strcmp(command->name, "help") == 0 ||
             strcmp(command->name, "measure") == 0 ||
             strcmp(command->name, "time_set") == 0)
        puts("ERR_ARGS");
    else
        printf("error: unknown command '%s', try help\n", command->name);
}