#pragma once

#include "fm_thread.h"
#include "sdr_dev.h"

struct fm_rcvr_ctx {
    sdr_rcvr_open_params_t open_params;
    sdr_rcvr_ops_t* ops;
    complex float* rcv_buf;
    uint32_t chunk;
};
typedef struct fm_rcvr_ctx fm_rcvr_ctx_t;

fm_thread_error_t fm_rcvr_thread_init(struct fm_thread_context *ctx);
fm_thread_error_t fm_rcvr_thread_process(struct fm_thread_context *ctx);
fm_thread_error_t fm_rcvr_thread_destroy(struct fm_thread_context *ctx);

