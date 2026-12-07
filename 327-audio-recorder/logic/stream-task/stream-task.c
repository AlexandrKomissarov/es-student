// stream-task.c
#include "stream-task/stream-task.h"
#include "platform/platform.h"

#include <stddef.h>

static stream_task_callback_t stream_on_frame;
static stream_state_t stream_state;
static uint8_t stream_bits;
static uint16_t stream_number;
static uint32_t stream_frames;
static uint32_t stream_total_samples;

void stream_task_init(stream_task_callback_t on_frame)
{
    stream_on_frame = on_frame;
    stream_state = STREAM_STATE_IDLE;
    stream_bits = 16;
    stream_number = 0;
    stream_frames = 0;
    stream_total_samples = 0;
}

bool stream_task_start(uint8_t bits)
{
    if (stream_state == STREAM_STATE_RUN || (bits != 8 && bits != 16) ||
        !platform_stream_start(bits))    
    {
        return false;
    }

    stream_bits = bits;
    stream_number = 0;
    stream_frames = 0;
    stream_total_samples = 0;
    stream_state = STREAM_STATE_RUN;
    return true;
}

void stream_task_stop(void)
{
    platform_stream_stop();
    stream_state = STREAM_STATE_IDLE;
}

stream_state_t stream_task_get_state(void)
{
    return stream_state;
}

uint8_t stream_task_get_bits(void)
{
    return stream_bits;
}

uint32_t stream_task_get_frames(void)
{
    return stream_frames;
}

uint32_t stream_task_get_samples(void)
{
    return stream_total_samples;
}

uint32_t stream_task_get_overruns(void)
{
    return platform_stream_overruns();
}

void stream_task_handle(void)
{
    if (stream_state != STREAM_STATE_RUN || stream_on_frame == NULL)
    {
        return;
    }

    uint32_t samples;
    const uint8_t *data = platform_stream_next(&samples);

    if (data == NULL)
    {
        return;
    }

    // байтов — отсчётов × 2 при 16 битах, отсчётов при 8
    uint32_t bytes = samples * (stream_bits / 8);

    stream_header_t header;
    header.sync_word = STREAM_SYNC_WORD;
    header.number = stream_number;
    header.count = (uint16_t)samples;

    // сначала отдать, потом вернуть буфер — функция отправляет, не возвращаясь
    stream_on_frame(&header, data, bytes);

    platform_stream_release();

    stream_number++;
    stream_frames++;
    stream_total_samples += samples;
}
