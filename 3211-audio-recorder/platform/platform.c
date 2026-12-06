// platform/platform.c
#include "platform/platform.h"
#include <pico/stdlib.h>
#include <hardware/gpio.h>
#include "hardware/adc.h"

#define LED_PIN 25          // встроенный светодиод
#define BUTTON_PIN 15       // кнопка на GP15
// вывод, через резистор заряжающий конденсатор RC-цепи
#define CHARGE_PIN 22
// вход АЦП: вывод GP26, канал 0
#define ADC_PIN 26
#define ADC_CHANNEL 0
// встроенный датчик температуры — канал 4
#define ADC_TEMP_CHANNEL 4
// опорное напряжение АЦП на плате Pico и число уровней 12-разрядного кода
#define ADC_VREF_V 3.3f
#define ADC_LEVELS 4096

static repeating_timer_t blink_timer;
static bool blink_running;
static volatile bool blink_on;
static volatile uint32_t blink_toggles;

// обработчик будильника индикатора
static bool on_blink(repeating_timer_t *timer)
{
    (void)timer;

    blink_on = !blink_on;
    gpio_put(LED_PIN, blink_on);
    blink_toggles++;

    // true — вызвать снова через тот же период
    return true;
}

bool platform_blink_start(uint32_t period_ms)
{
    if (period_ms < 10 || period_ms > 60000)
    {
        return false;
    }

    platform_blink_stop();
    blink_toggles = 0;

    // минус перед периодом — отсчитывать от начала прошлого вызова
    blink_running = add_repeating_timer_ms(-(int32_t)period_ms, on_blink, NULL, &blink_timer);
    return blink_running;
}

uint32_t platform_blink_stop(void)
{
    if (blink_running)
    {
        cancel_repeating_timer(&blink_timer);
        blink_running = false;
    }

    blink_on = false;
    gpio_put(LED_PIN, 0);
    return blink_toggles;
}
void platform_init(void)
{
    // 1. Сначала — инициализация стандартного ввода/вывода (USB/UART)
    stdio_init_all();

    // 2. Потом — настройка GPIO
    gpio_init(LED_PIN);
    gpio_set_dir(LED_PIN, GPIO_OUT);
    gpio_put(LED_PIN, 0);   // выключить светодиод

    gpio_init(BUTTON_PIN);
    // Кнопка подтянута к питанию, нажатие = 0
    gpio_pull_up(BUTTON_PIN);

    // 3. Напоследок — АЦП: включить модуль и отдать вывод аналоговому входу
    adc_init();
    adc_gpio_init(ADC_PIN);
    // 4. Включить питание встроенного датчика температуры
    adc_set_temp_sensor_enabled(true);

    gpio_init(CHARGE_PIN);
    gpio_set_dir(CHARGE_PIN, GPIO_OUT);
    gpio_put(CHARGE_PIN, 0);  // конденсатор разряжен, пока заряд не включат

}

void platform_led_set(bool on)
{
    gpio_put(LED_PIN, on ? 1 : 0);
}

bool platform_button_read(void)
{
    return gpio_get(BUTTON_PIN) == 0; // true, если нажата
}

void platform_charge_set(bool on) {
    gpio_put(CHARGE_PIN, on);
}

float platform_voltage_read(void)
{
    adc_select_input(ADC_CHANNEL);
    return adc_read() * ADC_VREF_V / ADC_LEVELS;
}

// температура кристалла по встроенному датчику, градусы Цельсия
float platform_temp_read(void)
{
    // выбрать канал датчика
    adc_select_input(ADC_TEMP_CHANNEL);

    // снять отсчёт и перевести код в вольты
    float volts = adc_read() * ADC_VREF_V / ADC_LEVELS;

    // перевести вольты в градусы: при 27 °C датчик даёт 0,706 В,
    // и падает на 1,721 мВ на градус (RP2040 Datasheet, 4.9.5)
    return 27.0f - (volts - 0.706f) / 0.001721f;
}
