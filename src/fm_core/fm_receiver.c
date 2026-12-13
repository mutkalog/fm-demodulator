#include "fm_receiver.h"
#include <stdio.h>
#include <stdlib.h>

fm_thread_error_t fm_rcvr_thread_init(struct fm_thread_context *ctx) {
    if(!ctx || !ctx->priv_data || !ctx->out_pipe || !ctx->out_pipe->queue
       || ctx->out_pipe->element_size != sizeof(float complex)) {
        return FM_THREAD_ERR_INVALID;
    }
    fm_rcvr_ctx_t *rcvr = ctx->priv_data;
    rcvr->last_error = FM_SDR_RCVR_ERR_OK;
    if(!rcvr->ops || !rcvr->dev_ctx || !rcvr->ops->open || !rcvr->ops->read
       || !rcvr->ops->close) {
        return FM_THREAD_ERR_INVALID;
    }
    rcvr->chunk = ctx->out_pipe->chunk_size_max;
    rcvr->rcv_buf = calloc(rcvr->chunk, sizeof(*rcvr->rcv_buf));
    if(!rcvr->rcv_buf) {
        return FM_THREAD_ERR_MEM;
    }
    rcvr->last_error = rcvr->ops->open(rcvr->dev_ctx, &rcvr->open_params);
    if(rcvr->last_error != FM_SDR_RCVR_ERR_OK) {
        return FM_THREAD_ERR_INIT;
    }
    rcvr->opened = true;
    return FM_THREAD_ERR_OK;
}

fm_thread_error_t fm_rcvr_thread_process(struct fm_thread_context *ctx) {
    fm_rcvr_ctx_t *rcvr = ctx->priv_data;
    ssize_t count = rcvr->ops->read(rcvr->dev_ctx, rcvr->rcv_buf, rcvr->chunk);
    if(count == -FM_SDR_RCVR_ERR_TIMEOUT) {
        printf("count == -FM_SDR_RCVR_ERR_TIMEOUT\n");
        return FM_THREAD_ERR_OK;
    }
    if(count < 0) {
        rcvr->last_error = (fm_sdr_rcvr_err_t) -count;
        printf("count < 0\n");
        return FM_THREAD_ERR_IO;
    }
    if(count == 0) {
        printf("DEBUG: count == 0\n");
        return FM_THREAD_ERR_EOF;
    }
    if((size_t) count > rcvr->chunk) {
        printf("DEBUG: count > rcvr->chunk\n");
        rcvr->last_error = FM_SDR_RCVR_ERR_BAD_VAL;
        return FM_THREAD_ERR_IO;
    }
    fm_samples_chunk_t block = {.samples = rcvr->rcv_buf, .size = count};
    fm_spsc_queue_error_t rc = fm_spsc_queue_produce(ctx->out_pipe, &block);
    if(rc == FM_SPSC_QUEUE_ERR_CLOSED || rc == FM_SPSC_QUEUE_ERR_ABORTED) {
        printf("rc == FM_SPSC_QUEUE_ERR_CLOSED || rc ==\n");
        return FM_THREAD_ERR_STOPPED;
    }
    return rc == FM_SPSC_QUEUE_ERR_OK ? FM_THREAD_ERR_OK : FM_THREAD_ERR_SYSTEM;
}

fm_thread_error_t fm_rcvr_thread_destroy(struct fm_thread_context *ctx) {
    if(!ctx || !ctx->priv_data) {
        return FM_THREAD_ERR_INVALID;
    }
    fm_rcvr_ctx_t *rcvr = ctx->priv_data;
    fm_sdr_rcvr_err_t rc = FM_SDR_RCVR_ERR_OK;
    if(rcvr->opened) {
        rc = rcvr->ops->close(rcvr->dev_ctx);
        rcvr->opened = false;
        if(rcvr->last_error == FM_SDR_RCVR_ERR_OK) {
            rcvr->last_error = rc;
        }
    }
    free(rcvr->rcv_buf);
    rcvr->rcv_buf = NULL;
    return rc == FM_SDR_RCVR_ERR_OK ? FM_THREAD_ERR_OK : FM_THREAD_ERR_IO;
}
