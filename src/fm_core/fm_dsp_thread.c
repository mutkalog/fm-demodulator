#include "fm_dsp_thread.h"
#include <stdlib.h>

fm_thread_error_t fm_dsp_thread_init(fm_thread_context_t *ctx) {
    if(!ctx || !ctx->priv_data || !ctx->in_pipe || !ctx->out_pipe
       || !ctx->in_pipe->queue || !ctx->out_pipe->queue
       || ctx->in_pipe->element_size != sizeof(float complex)
       || ctx->out_pipe->element_size != sizeof(int16_t)
       || ctx->out_pipe->chunk_size_max < ctx->in_pipe->chunk_size_max) {
        return FM_THREAD_ERR_INVALID;
    }
    fm_dsp_thread_ctx_t *dsp = ctx->priv_data;
    size_t capacity = ctx->in_pipe->chunk_size_max;
    dsp->iq = calloc(capacity, sizeof(*dsp->iq));
    dsp->pcm = calloc(capacity, sizeof(*dsp->pcm));
    if(!dsp->iq || !dsp->pcm) {
        return FM_THREAD_ERR_MEM;
    }
    dsp->last_error = fm_dsp_init(&dsp->dsp, &dsp->params, capacity);
    return dsp->last_error == FM_DSP_OK ? FM_THREAD_ERR_OK : FM_THREAD_ERR_INIT;
}

fm_thread_error_t fm_dsp_thread_process(fm_thread_context_t *ctx) {
    fm_dsp_thread_ctx_t *dsp = ctx->priv_data;
    fm_samples_chunk_t block = {.samples = dsp->iq};
    fm_spsc_queue_error_t rc = fm_spsc_queue_consume(
        ctx->in_pipe,
        &block,
        ctx->in_pipe->chunk_size_max
    );
    if(rc == FM_SPSC_QUEUE_ERR_CLOSED) {
        return FM_THREAD_ERR_EOF;
    }
    if(rc == FM_SPSC_QUEUE_ERR_ABORTED) {
        return FM_THREAD_ERR_STOPPED;
    }
    if(rc != FM_SPSC_QUEUE_ERR_OK) {
        return FM_THREAD_ERR_SYSTEM;
    }
    if(atomic_load(&ctx->state) != FM_THREAD_ST_RUNNING) {
        return FM_THREAD_ERR_STOPPED;
    }
    if(dsp->monitor && dsp->monitor->samples) {
        dsp->monitor->samples(dsp->monitor->ctx, dsp->iq, (size_t) block.size);
    }
    size_t written = 0;
    dsp->last_error = fm_dsp_process(
        &dsp->dsp,
        dsp->iq,
        (size_t) block.size,
        dsp->pcm,
        dsp->dsp.capacity,
        &written
    );
    if(dsp->last_error != FM_DSP_OK) {
        return FM_THREAD_ERR_IO;
    }
    if(!written) {
        return FM_THREAD_ERR_OK;
    }
    block.samples = dsp->pcm;
    block.size = (ssize_t) written;
    rc = fm_spsc_queue_produce(ctx->out_pipe, &block);
    if(rc == FM_SPSC_QUEUE_ERR_CLOSED || rc == FM_SPSC_QUEUE_ERR_ABORTED) {
        return FM_THREAD_ERR_STOPPED;
    }
    return rc == FM_SPSC_QUEUE_ERR_OK ? FM_THREAD_ERR_OK : FM_THREAD_ERR_SYSTEM;
}

fm_thread_error_t fm_dsp_thread_destroy(fm_thread_context_t *ctx) {
    if(!ctx || !ctx->priv_data) {
        return FM_THREAD_ERR_INVALID;
    }
    fm_dsp_thread_ctx_t *dsp = ctx->priv_data;
    fm_dsp_destroy(&dsp->dsp);
    free(dsp->iq);
    free(dsp->pcm);
    dsp->iq = NULL;
    dsp->pcm = NULL;
    return FM_THREAD_ERR_OK;
}
