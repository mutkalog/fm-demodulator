#include "fm_thread.h"
#include <errno.h>

static void abort_pipes(fm_thread_context_t *ctx) {
    if(ctx->in_pipe) {
        fm_spsc_queue_abort(ctx->in_pipe);
    }
    if(ctx->out_pipe) {
        fm_spsc_queue_abort(ctx->out_pipe);
    }
}

static void *thread_handler(void *data) {
    fm_thread_context_t *ctx = data;
    fm_thread_error_t rc = ctx->fm_thread_init(ctx);

    if(rc == FM_THREAD_ERR_OK) {
        fm_thread_state_t expected = FM_THREAD_ST_STARTING;
        if(!atomic_compare_exchange_strong(
               &ctx->state,
               &expected,
               FM_THREAD_ST_RUNNING
           )) {
            rc = FM_THREAD_ERR_STOPPED;
        }
    }
    while(rc < FM_THREAD_ERR_CRIT
          && atomic_load(&ctx->state) == FM_THREAD_ST_RUNNING) {
        rc = ctx->fm_thread_process(ctx);
    }
    if(rc < FM_THREAD_ERR_CRIT
       && atomic_load(&ctx->state) == FM_THREAD_ST_STOPPING) {
        rc = FM_THREAD_ERR_STOPPED;
    }
    if(rc != FM_THREAD_ERR_OK && rc != FM_THREAD_ERR_EOF) {
        abort_pipes(ctx);
    }
    fm_thread_error_t cleanup = ctx->fm_thread_destroy(ctx);
    if(cleanup != FM_THREAD_ERR_OK
       && (rc == FM_THREAD_ERR_OK || rc == FM_THREAD_ERR_EOF)) {
        rc = cleanup;
    }
    if(rc == FM_THREAD_ERR_OK || rc == FM_THREAD_ERR_EOF) {
        if(ctx->out_pipe) {
            fm_spsc_queue_close(ctx->out_pipe);
        }
    } else {
        abort_pipes(ctx);
    }
    ctx->result = rc;
    atomic_store(&ctx->state, FM_THREAD_ST_IDLE);
    return NULL;
}

int fm_thread_create(fm_thread_context_t *ctx) {
    if(!ctx || !ctx->priv_data || !ctx->fm_thread_init
       || !ctx->fm_thread_process || !ctx->fm_thread_destroy) {
        return EINVAL;
    }
    if(ctx->started) {
        return EBUSY;
    }
    atomic_store(&ctx->state, FM_THREAD_ST_STARTING);
    ctx->result = FM_THREAD_ERR_OK;
    int rc = pthread_create(&ctx->tid, NULL, thread_handler, ctx);
    if(rc) {
        atomic_store(&ctx->state, FM_THREAD_ST_IDLE);
        ctx->result = FM_THREAD_ERR_SYSTEM;
        return rc;
    }
    ctx->started = true;
    return 0;
}

void fm_thread_stop(fm_thread_context_t *ctx) {
    if(!ctx || !ctx->started) {
        return;
    }
    fm_thread_state_t state = atomic_load(&ctx->state);
    while(state == FM_THREAD_ST_STARTING || state == FM_THREAD_ST_RUNNING) {
        if(atomic_compare_exchange_weak(
               &ctx->state,
               &state,
               FM_THREAD_ST_STOPPING
           )) {
            abort_pipes(ctx);
            break;
        }
    }
}

fm_thread_error_t fm_thread_join(fm_thread_context_t *ctx) {
    if(!ctx || !ctx->started) {
        return FM_THREAD_ERR_INVALID;
    }
    if(pthread_join(ctx->tid, NULL)) {
        return FM_THREAD_ERR_SYSTEM;
    }
    ctx->started = false;
    return ctx->result;
}
