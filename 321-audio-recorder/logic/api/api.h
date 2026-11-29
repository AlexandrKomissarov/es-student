// logic/api/api.h
#pragma once

#include "../../stdio-text-protocol/include/stdio-text-protocol/stdio-text-protocol.h"
#include "telemetry-task/telemetry-task.h"
#include <stdbool.h>

// Только интерфейс: что можно вызвать снаружи
void api_handle(const command_t *command);

// печатает запись телеметрии строкой tm: <время, мкс> <напряжение, В> <температура, °C>
void api_print_telemetry(const telemetry_record_t *record);