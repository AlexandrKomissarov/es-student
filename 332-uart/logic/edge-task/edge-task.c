// edge-task.c
#include "edge-task.h"

#include "../../libs/systime/include/systime/systime.h"

// пороги фаз в вольтах
#define EMPTY_V 0.05f
#define RISE_V 2.0f
#define FULL_V 3.2f
#define FALL_V 1.3f

// наибольшая длительность фазы
#define TIMEOUT_US 2000000

// машина состояний замера
typedef enum {
    EDGE_IDLE,
    EDGE_DISCHARGE,
    EDGE_RISE,
    EDGE_CHARGE,
    EDGE_FALL,
} edge_state_t;

static edge_state_t state = EDGE_IDLE;
static platform_line_mode_t line_mode;
static edge_task_callback_t on_done;
static uint32_t phase_start_us;
static uint32_t rise_time_us;

// перейти в новое состояние: уровень на линии и начало фазы
static void enter(edge_state_t new_state, bool high)
{
    platform_line_set(line_mode, high);
    phase_start_us = systime_us();
    state = new_state;
}

// замер окончен: сначала состояние IDLE, затем функция результата
static void finish(bool ok, uint32_t rise_us, uint32_t fall_us)
{
    state = EDGE_IDLE;
    on_done(line_mode, ok, rise_us, fall_us);
}

bool edge_task_start(platform_line_mode_t mode, edge_task_callback_t callback)
{
    if (state != EDGE_IDLE)
    {
        return false;
    }

    line_mode = mode;
    on_done = callback;
    enter(EDGE_DISCHARGE, false);
    return true;
}
void edge_task_handle(void)
{
    if (state == EDGE_IDLE)
    {
        return;
    }

    // фаза дольше отведённого времени — порог не достигнут
    if (systime_us() - phase_start_us > TIMEOUT_US)
    {
        finish(false, 0, 0);
        return;
    }

    uint32_t now_us = systime_us();
    float volts = platform_voltage_read();

    switch (state)
    {
    case EDGE_DISCHARGE:
        // узел разряжен — единица на линии, начало отсчёта фронта вверх
        if (volts < EMPTY_V)
        {
            enter(EDGE_RISE, true);
        }
        break;

    case EDGE_RISE:
        // порог единицы достигнут, фронт вверх измерен
        if (volts > RISE_V)
        {
            rise_time_us = now_us - phase_start_us;
            enter(EDGE_CHARGE, true);
        }
        break;

    case EDGE_CHARGE:
        // узел дозаряжен — ноль на линии, начало отсчёта фронта вниз
        if (volts > FULL_V)
        {
            enter(EDGE_FALL, false);
        }
        break;

    case EDGE_FALL:
        // порог нуля достигнут, результат готов
        if (volts < FALL_V)
        {
            uint32_t fall_time_us = now_us - phase_start_us;
            finish(true, rise_time_us, fall_time_us);
        }
        break;

    case EDGE_IDLE:
        break;
    }
}