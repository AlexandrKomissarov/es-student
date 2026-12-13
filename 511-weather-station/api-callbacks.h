// 511-weather-station/api-callbacks.h
#pragma once

#include "middleware/middleware.h"
#include "stdio-text-protocol/stdio-text-protocol.h"

void api_init(middleware_t *middleware);
void api_handle(const command_t *command);
