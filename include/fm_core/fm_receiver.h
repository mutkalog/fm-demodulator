#pragma once

#include "fm_thread.h"
#include "fm_sdr_dev.h"

struct fm_rcvr_ctx {
    fm_sdr_rcvr_open_params_t open_params;
    const fm_sdr_rcvr_ops_t *ops;
    void *dev_ctx;
    complex float *rcv_buf;
    uint32_t chunk;
    bool opened;
    fm_sdr_rcvr_err_t last_error; /**< Read after join. */
};
typedef struct fm_rcvr_ctx fm_rcvr_ctx_t;

/**
 * @brief Open the configured IQ source.
 * @param ctx Worker with a zero-initialized, configured fm_rcvr_ctx_t.
 */
fm_thread_error_t fm_rcvr_thread_init(struct fm_thread_context *ctx);

/**
 * @brief Read and enqueue one IQ block.
 * @param ctx Initialized source worker.
 */
fm_thread_error_t fm_rcvr_thread_process(struct fm_thread_context *ctx);

/**
 * @brief Close the source and free its receive buffer.
 * @param ctx Source worker, including failed initialization.
 */
fm_thread_error_t fm_rcvr_thread_destroy(struct fm_thread_context *ctx);
