#pragma once

#include "fm_pipeline.h"

typedef struct {
    fm_dsp_params_t params;
    const fm_pipeline_monitor_t *monitor;
    fm_dsp_t dsp;
    float complex *iq;
    int16_t *pcm;
    fm_dsp_error_t last_error; /**< Read after join. */
} fm_dsp_thread_ctx_t;

/**
 * @brief Initialize the DSP worker.
 * @param ctx Worker with configured fm_dsp_thread_ctx_t.
 */
fm_thread_error_t fm_dsp_thread_init(fm_thread_context_t *ctx);

/**
 * @brief Decode and forward one IQ block.
 * @param ctx Initialized DSP worker.
 */
fm_thread_error_t fm_dsp_thread_process(fm_thread_context_t *ctx);

/**
 * @brief Release DSP worker resources.
 * @param ctx Worker, including failed initialization.
 */
fm_thread_error_t fm_dsp_thread_destroy(fm_thread_context_t *ctx);
