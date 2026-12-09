// logic/api/api-callbacks.c
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <ctype.h>
#include <string.h>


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
#include "../edge-task/edge-task.h"
#include "../uart-task/uart-task.h"
#include "../block-task/block-task.h"


// предел длины строки для эха: очередь приёма держит 32 символа,
// а задача читает её только после конца передачи
#define ECHO_MAX 32
// блок команды block — 64 байта, вдвое длиннее очереди приёма
#define BLOCK_SIZE 64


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

// печатает итог замера фронтов
static void print_edge(platform_line_mode_t mode, bool ok, uint32_t rise_us, uint32_t fall_us)
{
    const char *mode_name = mode == PLATFORM_LINE_PUSH_PULL ? "pp" : "od";

    if (!ok)
    {
        printf("edge %s: timeout\n", mode_name);
        return;
    }

    printf("edge %s: rise %.1f ms, fall %.1f ms\n",
           mode_name,
           (double)rise_us / 1000.0,
           (double)fall_us / 1000.0);
}

// запускает замер фронтов в выбранном режиме
static void cmd_edge(const command_t *command)
{
    platform_line_mode_t mode;

    if (command->argc != 1)
    {
        printf("error: usage edge pp|od\n");
        return;
    }

    if (strcmp(command->argv[0], "pp") == 0)
    {
        mode = PLATFORM_LINE_PUSH_PULL;
    }
    else if (strcmp(command->argv[0], "od") == 0)
    {
        mode = PLATFORM_LINE_OPEN_DRAIN;
    }
    else
    {
        printf("error: usage edge pp|od\n");
        return;
    }

    if (!edge_task_start(mode, print_edge))
    {
        printf("error: edge is busy\n");
        return;
    }
}

// байты подряд, непечатные — точкой
static void print_bytes(const uint8_t *data, size_t size)
{
    for (size_t i = 0; i < size; i++)
    {
        printf("%c", isprint(data[i]) ? data[i] : '.');
    }
}

// err: none или err: и через пробел FE, PE, BE, OE по битам признаков
static void print_errors(uint32_t errors)
{
    if (errors == 0)
    {
        printf("err: none");
        return;
    }

    printf("err:");
    if (errors & PLATFORM_UART_FE)
    {
        printf(" FE");
    }
    if (errors & PLATFORM_UART_PE)
    {
        printf(" PE");
    }
    if (errors & PLATFORM_UART_BE)
    {
        printf(" BE");
    }
    if (errors & PLATFORM_UART_OE)
    {
        printf(" OE");
    }
}

static void print_echo(const uint8_t *data, size_t size, uint32_t errors)
{
    printf("rx: ");
    print_bytes(data, size);
    printf(" ");
    print_errors(errors);
    printf("\n");
}

static void cmd_loop(const command_t *command)
{
    if (command->argc != 1 ||
        (strcmp(command->argv[0], "internal") != 0 &&
         strcmp(command->argv[0], "pins") != 0))
    {
        printf("error: usage loop internal|pins\n");
        return;
    }

    platform_uart_loop_set(strcmp(command->argv[0], "internal") == 0);
    printf("loop: %s\n", command->argv[0]);
}

static void cmd_echo(const command_t *command)
{
    if (command->argc != 1)
    {
        printf("error: usage echo <text>\n");
        return;
    }

    if (strlen(command->argv[0]) > ECHO_MAX)
    {
        printf("error: text longer than 32\n");
        return;
    }

    if (!uart_task_start(PLATFORM_UART0, PLATFORM_UART0,
                         (const uint8_t *)command->argv[0],
                         strlen(command->argv[0]), print_echo))
    {
        printf("error: uart is busy\n");
        return;
    }
}

// строка команды text: ровно 32 символа, столько же мест в очереди приёма
static const char text_line[] = "0123456789ABCDEFGHIJKLMNOPQRSTUV";

// целое число со знаком из аргумента
static bool parse_i32(const char *text, int32_t *number)
{
    if (text == NULL || *text == '\0')
    {
        return false;
    }

    errno = 0;

    char *end = NULL;
    long value = strtol(text, &end, 10);

    if (errno == ERANGE || *end != '\0' || value > INT32_MAX || value < INT32_MIN)
    {
        return false;
    }

    *number = (int32_t)value;
    return true;
}

// печатает обратный обмен и на этом обмен закончен
static void print_link_back(const uint8_t *data, size_t size, uint32_t errors)
{
    printf("1->0: ");
    print_bytes(data, size);
    printf(" ");
    print_errors(errors);
    printf("\n");
}

// печатает прямой обмен и запускает обратный: UART1 → UART0
static void print_link_forth(const uint8_t *data, size_t size, uint32_t errors)
{
    printf("0->1: ");
    print_bytes(data, size);
    printf(" ");
    print_errors(errors);
    printf("\n");

    // задача уже в IDLE, поэтому второй обмен она примет
    uart_task_start(PLATFORM_UART1, PLATFORM_UART0, data, size, print_link_back);
}

static void cmd_link(const command_t *command)
{
    if (command->argc != 1)
    {
        printf("error: usage link <text>\n");
        return;
    }

    if (strlen(command->argv[0]) > ECHO_MAX)
    {
        printf("error: text longer than 32\n");
        return;
    }

    if (!uart_task_start(PLATFORM_UART0, PLATFORM_UART1,
                         (const uint8_t *)command->argv[0],
                         strlen(command->argv[0]), print_link_forth))
    {
        printf("error: uart is busy\n");
        return;
    }
}

static void cmd_baud_shift(const command_t *command)
{
    int32_t percent;

    if (command->argc != 1 || !parse_i32(command->argv[0], &percent))
    {
        printf("error: usage baud_shift <percent>\n");
        return;
    }

    if (percent < -50 || percent > 50)
    {
        printf("error: percent must be -50..50\n");
        return;
    }

    // передатчик UART1 сдвигаем, приёмник UART0 остаётся на 115 207 бит/с
    uint32_t baud = (uint32_t)115200 * (100 + percent) / 100;
    uint32_t actual = platform_uart_baud_set(PLATFORM_UART1, baud);
    printf("baud_shift: uart1 %u baud\n", (unsigned)actual);
}

static void print_text(const uint8_t *data, size_t size, uint32_t errors)
{
    printf("text: %u chars ", (unsigned)size);
    print_bytes(data, size);
    printf(" ");
    print_errors(errors);
    printf("\n");
}

static void cmd_text(const command_t *command)
{
    (void)command;

    if (!uart_task_start(PLATFORM_UART1, PLATFORM_UART0,
                         (const uint8_t *)text_line,
                         sizeof(text_line) - 1, print_text))
    {
        printf("error: uart is busy\n");
        return;
    }
}

// блок команды block — 64 байта, вдвое длиннее очереди приёма
#define BLOCK_SIZE 64

// режим последнего запуска block: irq или poll, для строки результата
static bool block_irq_mode;

static void print_block(const uint8_t *data, size_t size, uint32_t errors)
{
    // прерывание больше не нужно: обмен закончен
    platform_uart_rx_irq_set(false);

    // блок: каждый байт равен своему номеру, от 0 до 63
    uint8_t pattern[BLOCK_SIZE];
    for (size_t i = 0; i < BLOCK_SIZE; i++)
    {
        pattern[i] = (uint8_t)i;
    }

    // принятые байты есть и совпадают с началом блока
    bool match = size > 0 && memcmp(data, pattern, size) == 0;

    printf("block %s: %u/64 %s, ",
           block_irq_mode ? "irq" : "poll",
           (unsigned)size,
           match ? "match" : "mismatch");
    print_errors(errors);
    printf("\n");
}

static void cmd_block(const command_t *command)
{
    if (command->argc != 1 ||
        (strcmp(command->argv[0], "irq") != 0 &&
         strcmp(command->argv[0], "poll") != 0))
    {
        printf("error: usage block irq|poll\n");
        return;
    }

    // блок: каждый байт равен своему номеру
    uint8_t block[BLOCK_SIZE];
    for (size_t i = 0; i < BLOCK_SIZE; i++)
    {
        block[i] = (uint8_t)i;
    }

    bool irq = strcmp(command->argv[0], "irq") == 0;
    block_irq_mode = irq;
    platform_uart_rx_irq_set(irq);

    if (!uart_task_start(PLATFORM_UART1, PLATFORM_UART0,
                         block, BLOCK_SIZE, print_block))
    {
        // обмен не принят — прерывание вернуть в выключенное состояние
        platform_uart_rx_irq_set(false);
        printf("error: uart is busy\n");
        return;
    }
}

// осциллограмма команды scope: блок АЦП на 8,2 мс и текст, который
// помещается в него на самой медленной скорости
#define SCOPE_SAMPLES PLATFORM_BLOCK_MAX
#define SCOPE_BAUD_MIN 9600
#define SCOPE_BAUD_DEFAULT 115200
#define SCOPE_TEXT_MAX 4

// принятое UART1: печать откладывается до готовности блока
static uint8_t scope_rx[SCOPE_TEXT_MAX];
static size_t scope_rx_size;
static uint32_t scope_rx_errors;

// скорость последнего запуска scope, для строки результата
static uint32_t scope_baud;

// запоминает принятое UART1 и его признаки ошибок
static void print_scope_rx(const uint8_t *data, size_t size, uint32_t errors)
{
    scope_rx_size = size > sizeof(scope_rx) ? sizeof(scope_rx) : size;
    memcpy(scope_rx, data, scope_rx_size);
    scope_rx_errors = errors;
}

static void print_scope(const uint16_t *samples, uint32_t count, uint32_t time_us)
{
    (void)time_us;

    // передача окончена, линия молчит — вернуть обоим модулям прежнюю скорость
    platform_uart_baud_set(PLATFORM_UART0, SCOPE_BAUD_DEFAULT);
    platform_uart_baud_set(PLATFORM_UART1, SCOPE_BAUD_DEFAULT);

    printf("scope: %u samples, %u Hz, %u baud, uart1 ",
           (unsigned)count, PLATFORM_SAMPLE_RATE_HZ, (unsigned)scope_baud);
    print_bytes(scope_rx, scope_rx_size);
    printf(" ");
    print_errors(scope_rx_errors);
    printf("\n");

    // отсчёты по 16 в строке через пробел
    for (uint32_t i = 0; i < count; i++)
    {
        printf("%u%s", (unsigned)samples[i],
               (i + 1) % 16 == 0 || i + 1 == count ? "\n" : " ");
    }

    printf("scope: end\n");
}

static void cmd_scope(const command_t *command)
{
    uint32_t baud;

    if (command->argc != 2 || !parse_u32(command->argv[0], &baud) ||
        strlen(command->argv[1]) > SCOPE_TEXT_MAX ||
        baud < SCOPE_BAUD_MIN || baud > SCOPE_BAUD_DEFAULT)
    {
        printf("error: usage scope <baud> <text>\n");
        return;
    }

    // скорость обоим модулям: UART0 передаёт, UART1 принимает
    platform_uart_baud_set(PLATFORM_UART0, baud);
    platform_uart_baud_set(PLATFORM_UART1, baud);
    scope_baud = baud;

    // сначала захват: на графике будет уровень покоя до старт-бита
    if (!block_task_start(SCOPE_SAMPLES, print_scope))
    {
        platform_uart_baud_set(PLATFORM_UART0, SCOPE_BAUD_DEFAULT);
        platform_uart_baud_set(PLATFORM_UART1, SCOPE_BAUD_DEFAULT);
        printf("error: adc busy\n");
        return;
    }

    // передача начнётся на следующей итерации суперцикла и закончится
    // раньше захвата: четыре символа на 9600 — это 4,2 мс из 8,2 мс блока
    if (!uart_task_start(PLATFORM_UART0, PLATFORM_UART1,
                         (const uint8_t *)command->argv[1],
                         strlen(command->argv[1]), print_scope_rx))
    {
        printf("error: uart is busy\n");
        return;
    }
}

// переводит слово в значение чётности, false — слово не из none|even|odd
static bool parity_of(const char *word, platform_parity_t *parity)
{
    if (strcmp(word, "none") == 0)
    {
        *parity = PLATFORM_PARITY_NONE;
        return true;
    }

    if (strcmp(word, "even") == 0)
    {
        *parity = PLATFORM_PARITY_EVEN;
        return true;
    }

    if (strcmp(word, "odd") == 0)
    {
        *parity = PLATFORM_PARITY_ODD;
        return true;
    }

    return false;
}

static void cmd_parity(const command_t *command)
{
    platform_parity_t rx_parity;
    platform_parity_t tx_parity;

    if (command->argc != 2 ||
        !parity_of(command->argv[0], &rx_parity) ||
        !parity_of(command->argv[1], &tx_parity))
    {
        printf("error: usage parity none|even|odd none|even|odd\n");
        return;
    }

    // первый — приёмник text (UART0), второй — передатчик text (UART1)
    platform_uart_parity_set(PLATFORM_UART0, rx_parity);
    platform_uart_parity_set(PLATFORM_UART1, tx_parity);

    printf("parity: uart0 %s, uart1 %s\n", command->argv[0], command->argv[1]);
}


static void cmd_button(const command_t *command)
{
    (void)command;
    printf("button: %s, presses %u\n",
           button_task_is_pressed() ? "pressed" : "released",
           (unsigned)button_task_get_press_count());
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
    { "edge", "rise and fall of the RC line: edge pp|od", cmd_edge },
    { "loop", "UART0 loopback: loop internal|pins", cmd_loop },
    { "echo", "text through UART0 and back: echo <text>", cmd_echo },
    { "link", "text from UART0 to UART1 and back: link <text>", cmd_link },
    { "baud_shift", "shift UART1 baud rate: baud_shift <percent>", cmd_baud_shift },
    { "text", "32 characters from UART1 to UART0", cmd_text },
    { "parity", "parity of UART0 and UART1: parity <rx> <tx>", cmd_parity },
    { "block", "64 bytes from UART1 to UART0: block irq|poll", cmd_block },
    { "scope", "UART0 line on ADC: scope <baud> <text>", cmd_scope },

};

// Счётчик команд
const uint32_t api_command_count = sizeof(api_commands) / sizeof(api_commands[0]);

