#pragma once

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include "fm_spsc_q.h"

typedef enum {
    FM_THREAD_ERR_OK = 0,
    FM_THREAD_ERR_INFO,
    FM_THREAD_ERR_WARN,
    FM_THREAD_ERR_OVERRUN = FM_THREAD_ERR_WARN,
    FM_THREAD_ERR_CRIT,
    FM_THREAD_ERR_INIT = FM_THREAD_ERR_CRIT,
    FM_THREAD_ERR_EOF,
    FM_THREAD_ERR_INVALID,
    FM_THREAD_ERR_MEM,
    FM_THREAD_ERR_IO,
    FM_THREAD_ERR_SYSTEM,
    FM_THREAD_ERR_STOPPED,
} fm_thread_error_t;

typedef enum {
    FM_THREAD_ST_IDLE = 0,
    FM_THREAD_ST_STARTING,
    FM_THREAD_ST_RUNNING,
    FM_THREAD_ST_STOPPING,
} fm_thread_state_t;

struct fm_thread_context {
    fm_spsc_queue_t *in_pipe;
    fm_spsc_queue_t *out_pipe;

    _Atomic fm_thread_state_t state;
    pthread_t tid;
    bool started;
    fm_thread_error_t result; /**< Read after join. */

    fm_thread_error_t (*fm_thread_init)(struct fm_thread_context *);
    fm_thread_error_t (*fm_thread_process)(struct fm_thread_context *);
    fm_thread_error_t (*fm_thread_destroy)(struct fm_thread_context *);

    void *priv_data; /**< Caller-owned until join. */
};
typedef struct fm_thread_context fm_thread_context_t;

/**
 * @brief Start a worker with its configured callbacks.
 * @param ctx Zero-initialized, configured context.
 * @return Zero or a pthread error code.
 */
int fm_thread_create(fm_thread_context_t *ctx);

/**
 * @brief Request stop and wake queue waiters.
 * @param ctx Started worker; call from its owner outside signal handlers.
 */
void fm_thread_stop(fm_thread_context_t *ctx);

/**
 * @brief Join a worker and return its final status.
 * @param ctx Started worker; call from its owner.
 */
fm_thread_error_t fm_thread_join(fm_thread_context_t *ctx);
