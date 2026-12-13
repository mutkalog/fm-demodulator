#pragma once

#include "fm_pcm_sink.h"
#include <stdio.h>

typedef struct {
    FILE *file;
    uint32_t sample_rate;
    uint32_t data_bytes;
    uint8_t buffer[4096];
} fm_wav_file_sink_ctx_t;

extern const fm_pcm_sink_ops_t fm_wav_file_sink_ops;
