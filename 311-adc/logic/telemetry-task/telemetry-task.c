// logic/telemetry-task/telemetry-task.c
#include "telemetry-task/telemetry-task.h"
#include "platform/platform.h"
#include "systime/systime.h"

#include <stddef.h>

// минимальный период телеметрии, мс
#define TELEMETRY_MIN_PERIOD_MS 10

static telemetry_task_callback_t telemetry_callback;
static telemetry_state_t telemetry_state;
static uint32_t telemetry_period_ms;
static uint64_t telemetry_next_us;

void telemetry_task_init(telemetry_task_callback_t on_record)
{
    telemetry_callback = on_record;
    telemetry_state = TELEMETRY_STATE_IDLE;
    telemetry_period_ms = 0;
    telemetry_next_us = 0;
}

bool telemetry_task_start(uint32_t period_ms)
{
    if (period_ms < TELEMETRY_MIN_PERIOD_MS)
    {
        return false;
    }

    telemetry_period_ms = period_ms;
    // первая запись — на ближайшей итерации: метка от текущего момента
    telemetry_next_us = systime_us();
    telemetry_state = TELEMETRY_STATE_RUN;
    return true;
}

void telemetry_task_stop(void)
{
    telemetry_state = TELEMETRY_STATE_IDLE;
}

telemetry_state_t telemetry_task_get_state(void)
{
    return telemetry_state;
}

uint32_t telemetry_task_get_period_ms(void)
{
    return telemetry_period_ms;
}

void telemetry_task_handle(void)
{
    if (telemetry_state != TELEMETRY_STATE_RUN)
    {
        return;
    }

    if (!systime_period_elapsed(&telemetry_next_us, (uint64_t)telemetry_period_ms * 1000))
    {
        return;
    }

    if (telemetry_callback == NULL)
    {
        return;
    }

    telemetry_record_t record;
    record.time_us = systime_us();
    record.voltage_v = platform_voltage_read();
    record.temp_c = platform_temp_read();

    telemetry_callback(&record);
}
