#include "fm_sink.h"
#include <stdlib.h>

fm_thread_error_t fm_sink_thread_init(fm_thread_context_t *ctx) {
    if(!ctx || !ctx->priv_data || !ctx->in_pipe || !ctx->in_pipe->queue
       || ctx->in_pipe->element_size != sizeof(int16_t)) {
        return FM_THREAD_ERR_INVALID;
    }
    fm_sink_ctx_t *sink = ctx->priv_data;
    sink->last_error = PCM_SINK_ERR_OK;
    if(!sink->ops || !sink->dev_ctx || !sink->ops->open || !sink->ops->write
       || !sink->ops->close) {
        return FM_THREAD_ERR_INVALID;
    }
    sink->count = 0;
    sink->offset = 0;
    sink->eof = false;
    sink->buffer = calloc(ctx->in_pipe->chunk_size_max, sizeof(*sink->buffer));
    if(!sink->buffer) {
        return FM_THREAD_ERR_MEM;
    }
    sink->last_error = sink->ops->open(sink->dev_ctx, &sink->open_params);
    if(sink->last_error != PCM_SINK_ERR_OK) {
        return FM_THREAD_ERR_INIT;
    }
    sink->opened = true;
    return FM_THREAD_ERR_OK;
}

fm_thread_error_t fm_sink_thread_process(fm_thread_context_t *ctx) {
    fm_sink_ctx_t *sink = ctx->priv_data;
    if(!sink->eof && sink->offset == sink->count) {
        samples_chunk_t block = {.samples = sink->buffer};
        spsc_queue_error_t rc = spsc_queue_consume(
            ctx->in_pipe,
            &block,
            ctx->in_pipe->chunk_size_max
        );
        if(rc == SPSC_QUEUE_ERR_ABORTED) {
            return FM_THREAD_ERR_STOPPED;
        }
        if(rc == SPSC_QUEUE_ERR_CLOSED) {
            sink->eof = true;
        } else if(rc != SPSC_QUEUE_ERR_OK) {
            return FM_THREAD_ERR_SYSTEM;
        } else {
            sink->count = (size_t) block.size;
            sink->offset = 0;
        }
    }
    if(atomic_load(&ctx->state) != FM_THREAD_ST_RUNNING) {
        return FM_THREAD_ERR_STOPPED;
    }
    if(sink->eof) {
        pcm_sink_err_t rc = sink->ops->drain ? sink->ops->drain(sink->dev_ctx)
                                             : PCM_SINK_ERR_OK;
        if(rc == PCM_SINK_ERR_TIMEOUT) {
            return FM_THREAD_ERR_OK;
        }
        sink->last_error = rc;
        return rc == PCM_SINK_ERR_OK ? FM_THREAD_ERR_EOF : FM_THREAD_ERR_IO;
    }

    size_t remaining = sink->count - sink->offset;
    ssize_t written =
        sink->ops->write(sink->dev_ctx, sink->buffer + sink->offset, remaining);
    if(written == -PCM_SINK_ERR_TIMEOUT) {
        return FM_THREAD_ERR_OK;
    }
    if(written < 0) {
        sink->last_error = (pcm_sink_err_t) -written;
        return FM_THREAD_ERR_IO;
    }
    if(!written || (size_t) written > remaining) {
        sink->last_error = PCM_SINK_ERR_BAD_VAL;
        return FM_THREAD_ERR_IO;
    }
    sink->offset += (size_t) written;
    return FM_THREAD_ERR_OK;
}

fm_thread_error_t fm_sink_thread_destroy(fm_thread_context_t *ctx) {
    if(!ctx || !ctx->priv_data) {
        return FM_THREAD_ERR_INVALID;
    }
    fm_sink_ctx_t *sink = ctx->priv_data;
    pcm_sink_err_t rc = PCM_SINK_ERR_OK;
    if(sink->opened) {
        rc = sink->ops->close(sink->dev_ctx);
        sink->opened = false;
        if(sink->last_error == PCM_SINK_ERR_OK) {
            sink->last_error = rc;
        }
    }
    free(sink->buffer);
    sink->buffer = NULL;
    return rc == PCM_SINK_ERR_OK ? FM_THREAD_ERR_OK : FM_THREAD_ERR_IO;
}
