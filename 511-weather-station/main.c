// 511-display/main.c
#include "api/api.h"
#include "api-callbacks.h"
#include "clock/clock.h"
#include "middleware/middleware.h"
#include "platform/platform.h"
#include "ui/ui.h"
#include "weather/weather.h"

#include <stdio.h>

#define GITHUB_USERNAME "AlexandrKomissarov"

enum { MEASURE_PERIOD_MS = 1000 };

int main(void)
{
    pif_t *pif = platform_init();
    middleware_t *middleware = middleware_init(pif);

    ui_t ui;
    if (!ui_init(&ui, &middleware->display, GITHUB_USERNAME))
        puts("error: ui init failed");

    clock_init(&pif->time);
    weather_init(&middleware->weather, &middleware->bme280);

    api_init(middleware);
    stdio_text_protocol_init();

    weather_update(&middleware->weather);
    ui_draw_measurements(&ui, weather_sample(&middleware->weather));
    uint64_t last_poll_ms = pif->time.now_ms(pif->time.context);

    while (1)
    {
        bool invalid_quotes;
        const command_t *command = stdio_text_protocol_handle_quoted(&invalid_quotes);
        if (command != NULL)
            api_handle(command);
        else if (invalid_quotes)
            puts("ERR_ARGS");

        uint64_t now_ms = pif->time.now_ms(pif->time.context);
        if (now_ms - last_poll_ms < MEASURE_PERIOD_MS)
            continue;

        last_poll_ms = now_ms;
        weather_update(&middleware->weather);
        ui_draw_measurements(&ui, weather_sample(&middleware->weather));

        clock_datetime_t datetime;
        char date[16], time[9];
        if (clock_get(&datetime))
        {
            clock_format(&datetime, date, sizeof date, time, sizeof time);
            ui_draw_clock(&ui, date, time);
        }
    }
}
