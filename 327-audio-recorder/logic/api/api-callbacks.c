// logic/api/api-callbacks.c
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>
#include "platform/platform.h"
#include "../stream-task/stream-task.h"
#include <math.h>

#include "api.h"

#include "../../firmware.h"

#include "../../libs/device/include/device/device.h"
#include "../../libs/profiling/include/profiling/profiling.h"
#include "../../libs/systime/include/systime/systime.h"
#include "../../libs/logging/include/logging/log.h"

#include "../led-task/led-task.h"
#include "../button-task/button-task.h"
#include "../pi-task/pi-task.h"
#include "../api/api-commands.h"
#include "../../stdio-text-protocol/include/stdio-text-protocol/stdio-text-protocol.h"
#include "../block-task/block-task.h"

// период телеметрии по умолчанию
#define TELEMETRY_DEFAULT_PERIOD_MS 100

// окно mic_level по умолчанию и окно mic_bias
#define MIC_DEFAULT_WINDOW_MS 100

// среднее и отклонение от среднего в кодах АЦП: среднеквадратичное и наибольшее
static void block_stats(const uint16_t *samples, uint32_t count, float *mean, float *rms, float *peak)
{
    uint32_t sum = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        sum += samples[i];
    }
    int32_t center = (int32_t)(sum / count);

    // в целых числах: в float на 8192 отсчётах ядро считало бы в 24 раза дольше
    uint64_t squares = 0;
    uint32_t largest = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        int32_t deviation = (int32_t)samples[i] - center;
        uint32_t size = deviation < 0 ? -deviation : deviation;
        squares += (uint64_t)(deviation * deviation);
        if (size > largest)
        {
            largest = size;
        }
    }

    *mean = (float)sum / count;
    *rms = sqrtf((float)squares / count);
    *peak = (float)largest;
}

// смещение микрофона: среднее блока в вольтах
static void print_mic_bias(const uint16_t *samples, uint32_t count, uint32_t time_us)
{
    (void)time_us;

    float mean;
    float rms;
    float peak;
    block_stats(samples, count, &mean, &rms, &peak);

    printf("mic: bias %.3f V\n", (double)platform_adc_volts(mean));
}

// уровень микрофона: отклонения от смещения в милливольтах
static void print_mic_level(const uint16_t *samples, uint32_t count, uint32_t time_us)
{
    (void)time_us;

    float mean;
    float rms;
    float peak;
    block_stats(samples, count, &mean, &rms, &peak);

    // окно — длительность блока в миллисекундах
    uint32_t window_ms = count * 1000 / PLATFORM_SAMPLE_RATE_HZ;

    printf("mic: level %.1f mV rms, peak %.1f mV, %u ms\n",
           (double)platform_adc_volts(rms) * 1000.0,
           (double)platform_adc_volts(peak) * 1000.0,
           (unsigned)window_ms);
}

// запуск захвата блока для команд dma_cap, mic_bias и mic_level
static void start_block(uint32_t count, block_task_callback_t on_block)
{
    if (telemetry_task_get_state() != TELEMETRY_STATE_IDLE ||
        !block_task_start(count, on_block))
    {
        printf("error: adc busy\n");
        return;
    }
}



static bool parse_u32(const char *text, uint32_t *number)
{
    if (text == NULL || *text == '\0')
    {
        return false;
    }

    // strtoul() принимает минус; для прибора это не число
    if (*text == '-' || *text == '+')
    {
        return false;
    }

    errno = 0;

    char *end = NULL;
    unsigned long value = strtoul(text, &end, 10);

    if (errno == ERANGE || *end != '\0' || value > UINT32_MAX)
    {
        return false;
    }

    *number = (uint32_t)value;
    return true;
}

static void cmd_pi_start(const command_t *command)
{
    uint32_t terms = 1000000;

    if (command->argc > 1)
    {
        printf("error: usage pi_start [terms]\n");
        return;
    }

    if (command->argc == 1 && !parse_u32(command->argv[0], &terms))
    {
        printf("error: usage pi_start [terms]\n");
        return;
    }

    if (terms == 0)
    {
        printf("error: terms must be greater than 0\n");
        return;
    }

    if (!pi_task_start(terms))
    {
        printf("error: pi is busy\n");
        return;
    }

    printf("pi: started, %u terms\n", (unsigned)terms);
}

static void cmd_pi(const command_t *command)
{
    (void)command;

    switch (pi_task_get_state())
    {
    case PI_STATE_IDLE:
        printf("pi: not started\n");
        break;

    case PI_STATE_RUNNING:
        printf("pi: running\n");
        break;

    case PI_STATE_READY:
    {
        double pi;
        uint32_t time_ms;

        pi_task_get_result(&pi, &time_ms);
        printf("pi: %.9f in %u ms\n", pi, (unsigned)time_ms);
        break;
    }
    }
}

static void cmd_info(const command_t *command)
{
    (void)command;

    device_info_t info;
    device_get_info(&info);

    printf("name: %s\n", FIRMWARE_NAME);
    printf("version: %s\n", FIRMWARE_VERSION);
    printf("project: %s\n", FIRMWARE_PROJECT);
    printf("repo: %s\n", FIRMWARE_REPO);
    printf("board: %s\n", info.board);
    printf("serial: %s\n", info.serial);
    printf("chip: manufacturer 0x%03x, part 0x%04x, revision %u\n",
           (unsigned)info.chip_manufacturer,
           (unsigned)info.chip_part,
           (unsigned)info.chip_revision);
    printf("pico-sdk: %s\n", info.sdk_version);
}

static void cmd_uptime(const command_t *command)
{
    (void)command;

    printf("uptime: %llu ms\n", (unsigned long long)(systime_us() / 1000));
}

static void cmd_profiling(const command_t *command)
{
    (void)command;

#if PROFILING_ENABLED
    profiling_result_t result;

    for (uint32_t id = 0; id < PROFILING_STOPWATCH_COUNT; id++)
    {
        if (profiling_get(id, &result))
        {
            printf("%-10s count %-10u mean %.2f us  max %u us\n",
                   result.name, (unsigned)result.count,
                   result.mean_us, (unsigned)result.max_us);
        }
    }
#else
    printf("profiling is disabled in this build\n");
#endif
}


static void cmd_profiling_reset(const command_t *command)
{
    (void)command;

    profiling_reset();
    printf("profiling reset\n");
}

// единый ответ всех команд светодиода
static void print_led_state(void)
{
    const char *state_name = "off";

    switch (led_task_get_state())
    {
    case LED_STATE_OFF:
        state_name = "off";
        break;

    case LED_STATE_ON:
        state_name = "on";
        break;

    case LED_STATE_BLINK:
        state_name = "blink";
        break;
    }

    printf("led: %s, period %u ms\n", state_name, (unsigned)led_task_get_period_ms());
}

static void cmd_led_enable(const command_t *command)
{
    (void)command;
    led_task_set_state(LED_STATE_ON);
    print_led_state();
}

static void cmd_led_disable(const command_t *command)
{
    (void)command;
    led_task_set_state(LED_STATE_OFF);
    print_led_state();
}

static void cmd_led_blink(const command_t *command)
{
    (void)command;
    led_task_set_state(LED_STATE_BLINK);
    print_led_state();
}

static void cmd_led_period(const command_t *command)
{
    uint32_t period_ms;

    // неверно задан аргумент (нет, лишние, не цифры, переполнение) — отказ с подсказкой
    if (command->argc != 1 || !parse_u32(command->argv[0], &period_ms))
    {
        printf("error: usage led_period <period_ms>\n");
        return;
    }

    // годится ли такой период, решает задача светодиода
    if (!led_task_set_period_ms(period_ms))
    {
        printf("error: period_ms must be greater than 0\n");
        return;
    }

    print_led_state();
}

// напряжение на GP26 у platform, ответ voltage: <напряжение> V
static void cmd_get_voltage(const command_t *command)
{
     (void)command;

    if (platform_adc_busy())
    {
        printf("error: adc busy\n");
        return;
    }

    printf("voltage: %.3f V\n", platform_voltage_read());
}

// температура у platform, ответ temp: <температура> C
static void cmd_get_temp(const command_t *command)
{
    (void)command;

    if (platform_adc_busy())
    {
        printf("error: adc busy\n");
        return;
    }

    printf("temp: %.1f C\n", platform_temp_read());
}

static void cmd_tm_start(const command_t *command)
{
    uint32_t period_ms = TELEMETRY_DEFAULT_PERIOD_MS;

    if (command->argc > 1)
    {
        printf("error: usage tm_start [<period_ms>]\n");
        return;
    }

    if (command->argc == 1 && !parse_u32(command->argv[0], &period_ms))
    {
        printf("error: usage tm_start [<period_ms>]\n");
        return;
    }

    // АЦП занят захватом — телеметрии лучше подождать
    if (platform_adc_busy())
    {
        printf("error: adc busy\n");
        return;
    }

    if (!telemetry_task_start(period_ms))
    {
        printf("error: period_ms must be at least 10\n");
        return;
    }

    printf("telemetry: started, period %u ms\n", (unsigned)period_ms);
}

static void cmd_tm_stop(const command_t *command)
{
    (void)command;
    telemetry_task_stop();
    printf("telemetry: stopped\n");
}
// запись телеметрии одной строкой: время, напряжение, температура
void api_print_telemetry(const telemetry_record_t *record)
{
    printf("tm: %llu %.3f %.1f\n",
           (unsigned long long)record->time_us,
           record->voltage_v,
           record->temp_c);
}

static void cmd_button(const command_t *command)
{
    (void)command;
    printf("button: %s, presses %u\n",
           button_task_is_pressed() ? "pressed" : "released",
           (unsigned)button_task_get_press_count());
}

static void charge_on(const command_t *cmd) {
    platform_charge_set(true);
    printf("charge: on\r\n");
}

static void charge_off(const command_t *cmd) {
    platform_charge_set(false);
    printf("charge: off\r\n");
}

// индикатор записи: мигание по будильнику платформы
static void cmd_timer_blink_start(const command_t *command)
{
    uint32_t period_ms;

    // неверно задан аргумент (нет, лишние, не цифры, переполнение) — отказ с подсказкой
    if (command->argc != 1 || !parse_u32(command->argv[0], &period_ms))
    {
        printf("error: usage timer_blink_start <period_ms>\n");
        return;
    }

    // годится ли период, решает platform
    if (!platform_blink_start(period_ms))
    {
        printf("error: period_ms must be 10..60000\n");
        return;
    }

    // светодиод теперь ведёт будильник, задача светодиода его не трогает
    led_task_set_state(LED_STATE_OFF);

    printf("timer_blink: started, period %u ms\n", (unsigned)period_ms);
}

static void cmd_timer_blink_stop(const command_t *command)
{
    (void)command;

    printf("timer_blink: stopped, %u toggles\n", (unsigned)platform_blink_stop());
}
static void cmd_cap_start(const command_t *command)
{
    uint32_t count;
    uint32_t period_us;

    // неверно заданы аргументы (не два или не числа) — отказ с подсказкой
    if (command->argc != 2 ||
        !parse_u32(command->argv[0], &count) ||
        !parse_u32(command->argv[1], &period_us))
    {
        printf("error: usage cap_start <N> <period_us>\n");
        return;
    }

    if (count == 0 || count > PLATFORM_CAPTURE_MAX || period_us < 10)
    {
        printf("error: N must be 1..2000, period_us at least 10\n");
        return;
    }

    // телеметрия тоже читает АЦП — вторым пользователем быть нельзя
    if (telemetry_task_get_state() != TELEMETRY_STATE_IDLE ||
        !platform_capture_start(count, period_us))
    {
        printf("error: adc busy\n");
        return;
    }

    printf("capture: started, %u samples, period %u us\n",
           (unsigned)count, (unsigned)period_us);
}
static void cmd_cap_dump(const command_t *command)
{
    (void)command;

    if (!platform_capture_done())
    {
        printf("error: no capture\n");
        return;
    }

    platform_capture_t capture;
    platform_capture_get(&capture);

    printf("capture: %u samples, period %u us, interval %u..%u us, handler %.1f %%\n",
           (unsigned)capture.count,
           (unsigned)capture.period_us,
           (unsigned)capture.min_interval_us,
           (unsigned)capture.max_interval_us,
           (double)capture.handler_percent);

    // коды строками по 16
    for (uint32_t i = 0; i < capture.count; i++)
    {
        if (i % 16 == 0)
        {
            printf("cap: ");
        }

        printf("%u", (unsigned)capture.samples[i]);

        if (i % 16 == 15 || i + 1 == capture.count)
        {
            printf("\r\n");
        }
        else
        {
            printf(" ");
        }
    }
}
// наименьший, наибольший и средний код блока
static void print_dma_cap(const uint16_t *samples, uint32_t count, uint32_t time_us)
{
    uint16_t min_code = UINT16_MAX;
    uint16_t max_code = 0;
    uint32_t sum = 0;

    for (uint32_t i = 0; i < count; i++)
    {
        if (samples[i] < min_code)
        {
            min_code = samples[i];
        }
        if (samples[i] > max_code)
        {
            max_code = samples[i];
        }
        sum += samples[i];
    }

    float mean = (float)sum / (float)count;
    uint64_t expected_us = (uint64_t)count * 1000000 / PLATFORM_SAMPLE_RATE_HZ;

    printf("dma_cap: %u samples in %u us, expected %llu us, min %u max %u mean %.1f\n",
           (unsigned)count,
           (unsigned)time_us,
           (unsigned long long)expected_us,
           (unsigned)min_code,
           (unsigned)max_code,
           (double)mean);
}

static void cmd_dma_cap(const command_t *command)
{
    uint32_t count;

    // аргумент не один или не число — отказ с подсказкой
    if (command->argc != 1 || !parse_u32(command->argv[0], &count))
    {
        printf("error: usage dma_cap <N>\n");
        return;
    }

    if (count == 0 || count > PLATFORM_BLOCK_MAX)
    {
        printf("error: N must be 1..8192\n");
        return;
    }

    start_block(count, print_dma_cap);
}

// отправляет кадр потока: заголовок и байты отсчётов как они лежат в памяти
void api_send_frame(const stream_header_t *header, const uint8_t *data, uint32_t bytes)
{
    platform_write(header, sizeof(*header));
    platform_write(data, bytes);
}

// период индикатора записи во время потока
#define STREAM_BLINK_PERIOD_MS 250

static void cmd_stream_start(const command_t *command)
{
    uint32_t bits = 16;

    if (command->argc > 1)
    {
        printf("error: usage stream_start [8|16]\n");
        return;
    }

    if (command->argc == 1 && !parse_u32(command->argv[0], &bits))
    {
        printf("error: usage stream_start [8|16]\n");
        return;
    }

    if (bits != 8 && bits != 16)
    {
        printf("error: usage stream_start [8|16]\n");
        return;
    }

    // идёт телеметрия или задача не начала поток — АЦП занят
    if (telemetry_task_get_state() != TELEMETRY_STATE_IDLE ||
        !stream_task_start((uint8_t)bits))
    {
        printf("error: adc busy\n");
        return;
    }

    // индикатор записи: мигание по будильнику платформы
    platform_blink_start(STREAM_BLINK_PERIOD_MS);
    led_task_set_state(LED_STATE_OFF);

    printf("stream: started, %u Hz, %u bit\n",
           (unsigned)PLATFORM_SAMPLE_RATE_HZ, (unsigned)bits);
}

static void cmd_stream_stop(const command_t *command)
{
    (void)command;

    if (stream_task_get_state() == STREAM_STATE_IDLE)
    {
        printf("stream: not started\n");
        return;
    }

    stream_task_stop();
    platform_blink_stop();

    printf("stream: stopped, %u frames, %u samples, %u overruns\n",
           (unsigned)stream_task_get_frames(),
           (unsigned)stream_task_get_samples(),
           (unsigned)stream_task_get_overruns());
}

// тон на GP20 у platform
static void cmd_generate_tone(const command_t *command)
{
    uint32_t freq_hz;

    // не один аргумент или не число — отказ с подсказкой
    if (command->argc != 1 || !parse_u32(command->argv[0], &freq_hz))
    {
        printf("error: usage generate_tone <Hz>\n");
        return;
    }

    if (!platform_tone_set(freq_hz))
    {
        printf("error: Hz must be 0 or 20..20000\n");
        return;
    }

    if (freq_hz == 0)
    {
        printf("tone: off\n");
    }
    else
    {
        printf("tone: %u Hz\n", (unsigned)freq_hz);
    }
}

// включает сторожевой таймер у platform
static void cmd_wdt_enable(const command_t *command)
{
    uint32_t timeout_ms;

    // не один аргумент или не число — отказ с подсказкой
    if (command->argc != 1 || !parse_u32(command->argv[0], &timeout_ms))
    {
        printf("error: usage wdt_enable <timeout_ms>\n");
        return;
    }

    if (!platform_watchdog_enable(timeout_ms))
    {
        printf("error: timeout_ms must be 1..8388\n");
        return;
    }

    printf("wdt: enabled, timeout %u ms\n", (unsigned)timeout_ms);
}

// вешает суперцикл навсегда: то зависание, от которого защищает сторожевой таймер
static void cmd_hang(const command_t *command)
{
    printf("hang: superloop stopped\n");

    // суперцикл больше не идёт, прерывания приходят как прежде
    while (1)
    {
    }
}

// причина прошлого сброса у platform
static void cmd_reset_reason(const command_t *command)
{
    (void)command;

    uint32_t restarts;
    bool by_watchdog = platform_watchdog_caused_reset(&restarts);

    printf("reset: %s, restarts %u\n",
           by_watchdog ? "watchdog" : "other",
           (unsigned)restarts);
}
// смещение микрофона: среднее блока 4410 отсчётов
static void cmd_mic_bias(const command_t *command)
{
    (void)command;
    start_block(4410, print_mic_bias);
}

// уровень микрофона за окно до 185 мс
static void cmd_mic_level(const command_t *command)
{
    uint32_t window_ms = MIC_DEFAULT_WINDOW_MS;

    // больше одного аргумента или не число — отказ с подсказкой
    if (command->argc > 1)
    {
        printf("error: usage mic_level [<ms>]\n");
        return;
    }

    if (command->argc == 1 && !parse_u32(command->argv[0], &window_ms))
    {
        printf("error: usage mic_level [<ms>]\n");
        return;
    }

    // число отсчётов — в uint64_t, аргумент может быть любым
    uint64_t samples = (uint64_t)window_ms * PLATFORM_SAMPLE_RATE_HZ / 1000;

    if (samples == 0 || samples > PLATFORM_BLOCK_MAX)
    {
        printf("error: ms must be 1..185\n");
        return;
    }

    start_block((uint32_t)samples, print_mic_level);
}

// таблица команд прибора; help в таблице нет —
// api_handle() печатает справку прямо из этой таблицы
const api_command_t api_commands[] = {
    { "info", "device passport", cmd_info },
    { "uptime", "time since reset", cmd_uptime },
    { "led_enable", "led on", cmd_led_enable },
    { "led_disable", "led off", cmd_led_disable },
    { "led_blink", "blink the led", cmd_led_blink },
    { "led_period", "set blink period: led_period <period_ms>", cmd_led_period },
    { "button", "button state and presses", cmd_button },
    { "pi_start", "start pi calculation: pi_start [terms]", cmd_pi_start },
    { "pi", "pi result or state", cmd_pi },
    { "profiling", "stopwatch results", cmd_profiling },
    { "profiling_reset", "reset stopwatch results", cmd_profiling_reset },
    { "get_voltage", "voltage on GP26, ADC input 0", cmd_get_voltage },
    { "get_temp", "chip temperature, degrees Celsius", cmd_get_temp },
    { "tm_start", "start telemetry: tm_start [<period_ms>]", cmd_tm_start },
    { "tm_stop", "stop telemetry", cmd_tm_stop },
    {"charge_on", "включить заряд RC-цепи", charge_on},
    {"charge_off", "выключить заряд RC-цепи", charge_off},
    { "timer_blink_start", "blink led by timer: timer_blink_start <period_ms>", cmd_timer_blink_start },
    { "timer_blink_stop", "stop timer blink, number of toggles", cmd_timer_blink_stop },
    { "cap_start", "capture adc samples: cap_start <N> <period_us>", cmd_cap_start },
    { "cap_dump", "print captured samples and intervals", cmd_cap_dump },
    { "dma_cap", "capture block by dma: dma_cap <N>", cmd_dma_cap },
    { "stream_start", "start audio stream: stream_start [8|16]", cmd_stream_start },
    { "stream_stop", "stop audio stream, totals", cmd_stream_stop },
    { "generate_tone", "play tone on GP20: generate_tone <Hz>", cmd_generate_tone },
    { "wdt_enable", "start watchdog: wdt_enable <timeout_ms>", cmd_wdt_enable },
    { "hang", "stop the superloop for testing", cmd_hang },
    { "reset_reason", "cause of the last reset", cmd_reset_reason },
    { "mic_bias", "microphone bias voltage", cmd_mic_bias },
    { "mic_level", "microphone level: mic_level [<ms>]", cmd_mic_level },

};

// Счётчик команд
const uint32_t api_command_count = sizeof(api_commands) / sizeof(api_commands[0]);
