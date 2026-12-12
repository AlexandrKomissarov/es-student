// 421-bme/main.c
#include "api/api.h"
#include "platform/platform.h"
#include "stdio-text-protocol/stdio-text-protocol.h"
#include "logic/logic.h"

int main(void)
{
    platform_init();

    for (;;)
    {
        const command_t *command = stdio_text_protocol_handle();
        if (command != NULL)
        {
            api_handle(command);
        }
        logic_handle();
    }
}

