#pragma once

#include "pcm_sink.h"
#include <stdio.h>

typedef struct {
    FILE *file;
    uint32_t sample_rate;
    uint32_t data_bytes;
    uint8_t buffer[4096];
} wav_file_sink_ctx_t;

extern const pcm_sink_ops_t wav_file_sink_ops;
