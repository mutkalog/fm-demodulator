#pragma once

#include "fm_thread.h"
#include "fm_pcm_sink.h"

typedef struct {
    fm_pcm_sink_open_params_t open_params;
    const fm_pcm_sink_ops_t *ops;
    void *dev_ctx;
    int16_t *buffer;
    size_t count;
    size_t offset;
    bool opened;
    bool eof;
    fm_pcm_sink_err_t last_error; /**< Read after join. */
} fm_sink_ctx_t;

/**
 * @brief Open the configured PCM sink.
 * @param ctx Worker with a zero-initialized, configured fm_sink_ctx_t.
 */
fm_thread_error_t fm_sink_thread_init(fm_thread_context_t *ctx);

/**
 * @brief Consume PCM and advance output or draining.
 * @param ctx Initialized sink worker.
 */
fm_thread_error_t fm_sink_thread_process(fm_thread_context_t *ctx);

/**
 * @brief Close output and free its buffer.
 * @param ctx Sink worker, including failed initialization.
 */
fm_thread_error_t fm_sink_thread_destroy(fm_thread_context_t *ctx);
