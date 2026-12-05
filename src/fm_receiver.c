#include "fm_receiver.h"
#include <stdlib.h>
#include "iq_file_dev.h"
#include "hackrf_one_dev.h"

fm_thread_error_t fm_rcvr_thread_init(struct fm_thread_context *ctx) {
    if(!ctx) {
        return FM_THREAD_ERR_INVALID;
    }
    if(!ctx->out_pipe) {
        return FM_THREAD_ERR_INVALID;
    }

    fm_rcvr_ctx_t *rcvr_ctx = (fm_rcvr_ctx_t *) ctx->priv_data;

    rcvr_ctx->chunk = ctx->out_pipe->chunk_size_max;
    rcvr_ctx->rcv_buf = calloc(rcvr_ctx->chunk, sizeof(complex float));
    if(!rcvr_ctx->rcv_buf) {
        return FM_THREAD_ERR_MEM;
    }

    switch(rcvr_ctx->open_params.dev_type) {
        case SDR_RCVR_TYPE_HACKRF:
            rcvr_ctx->ops = &hackrf_one_ops;
            break;
        case SDR_RCVR_TYPE_FILE:
            rcvr_ctx->ops = &iq_file_ops;
            break;
        default:
            rcvr_ctx->ops = NULL;
    }

    if(!rcvr_ctx->ops) {
        return FM_THREAD_ERR_INVALID;
    }

    int err = rcvr_ctx->ops->open(&rcvr_ctx->open_params);
    if(err) {
        return FM_THREAD_ERR_INIT;
    }

    printf("end init\n");
    return FM_THREAD_ERR_OK;
}

fm_thread_error_t fm_rcvr_thread_process(struct fm_thread_context *ctx) {
    printf("start process\n");
    static samples_chunk_t chunk;
    static int i = 0;
    fm_rcvr_ctx_t *rcvr_ctx = (fm_rcvr_ctx_t *) ctx->priv_data;
    chunk.samples = rcvr_ctx->rcv_buf;

    chunk.size = rcvr_ctx->ops->read(chunk.samples, rcvr_ctx->chunk);
    if(chunk.size < 0) {
        spsc_queue_abort(ctx->out_pipe);
        return FM_THREAD_ERR_INIT;
    }
    if(chunk.size == 0) {
        spsc_queue_close(ctx->out_pipe);
        return FM_THREAD_ERR_EOF;
    }

    spsc_queue_error_t rc = spsc_queue_produce(ctx->out_pipe, &chunk);
    if(rc == SPSC_QUEUE_ERR_CLOSED || rc == SPSC_QUEUE_ERR_ABORTED) {
        return FM_THREAD_ERR_EOF;
    }
    if(rc) {
        spsc_queue_abort(ctx->out_pipe);
        return FM_THREAD_ERR_INIT;
    }

    return FM_THREAD_ERR_OK;
}

fm_thread_error_t fm_rcvr_thread_destroy(struct fm_thread_context *ctx) {
    return FM_THREAD_ERR_OK;
}
