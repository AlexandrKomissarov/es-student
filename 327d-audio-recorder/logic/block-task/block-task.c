// block-task.c
#include "block-task/block-task.h"
#include "platform/platform.h"
#include <stddef.h>

static block_task_callback_t block_callback;
static uint32_t block_count;

bool block_task_start(uint32_t count, block_task_callback_t on_block)
{
    if (on_block == NULL || !platform_block_start(count))
    {
        return false;
    }

    block_callback = on_block;
    block_count = count;
    return true;
}

void block_task_handle(void)
{
    if (block_callback == NULL || !platform_block_done())
    {
        return;
    }

    // забыть функцию до вызова — она сама может запустить следующий захват
    block_task_callback_t on_block = block_callback;
    uint32_t count = block_count;
    block_callback = NULL;
    block_count = 0;

    on_block(platform_block_samples(), count, platform_block_time_us());
}
