#pragma once

#include "fm_dsp.h"
#include "fm_receiver.h"
#include "fm_sink.h"

#define FM_PIPELINE_THREAD_COUNT 3
#define FM_PIPELINE_START_TIMEOUT_MS 2000
#define FM_PIPELINE_CHECK_INTERVAL_MS 10

typedef struct {
    fm_thread_state_t source;
    fm_thread_state_t dsp;
    fm_thread_state_t sink;
    uint32_t iq_count;
    uint32_t pcm_count;
    uint32_t queue_size;
} fm_pipeline_snapshot_t;

typedef struct {
    void *ctx;
    /** Called on the coordinator; return true to request shutdown. */
    bool (*update)(void *ctx, const fm_pipeline_snapshot_t *snapshot);
    /** Called concurrently on the DSP worker; never block or retain iq. */
    void (*samples)(void *ctx, const float complex *iq, size_t count);
} fm_pipeline_monitor_t;

typedef struct {
    fm_rcvr_ctx_t *source;
    fm_sink_ctx_t *sink;
    fm_dsp_params_t dsp;
    uint32_t block_size;
    uint32_t queue_size;
    const atomic_int
        *stop_requested; /**< Nonzero requests stop; NULL disables. */
    const fm_pipeline_monitor_t *monitor; /**< Optional, owned until join. */
} fm_pipeline_config_t;

typedef enum {
    FM_PIPELINE_OK = 0,
    FM_PIPELINE_STOPPED,
    FM_PIPELINE_INVALID,
    FM_PIPELINE_NOMEM,
    FM_PIPELINE_SYSTEM,
    FM_PIPELINE_WORKER,
    FM_PIPELINE_TIMEOUT,
} fm_pipeline_error_t;

typedef struct {
    fm_thread_error_t source;
    fm_thread_error_t dsp;
    fm_thread_error_t sink;
    fm_dsp_error_t dsp_error;
    int system_error;
} fm_pipeline_result_t;

/**
 * @brief Run and join the source, DSP, and sink workers.
 * @param config Pipeline settings and caller-owned contexts.
 * @param result Final worker statuses.
 */
fm_pipeline_error_t fm_pipeline_run(
    const fm_pipeline_config_t *config,
    fm_pipeline_result_t *result
);
