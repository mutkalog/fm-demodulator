#pragma once

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include "spsc_q.h"

typedef enum {
    FM_THREAD_ERR_OK = 0,
    FM_THREAD_ERR_INFO,  // Info errors below that
    FM_THREAD_ERR_WARN,  // Warn errors below that
    FM_THREAD_ERR_OVERRUN = FM_THREAD_ERR_WARN,
    FM_THREAD_ERR_CRIT,  // Critical errors below that
    FM_THREAD_ERR_INIT = FM_THREAD_ERR_CRIT,
    FM_THREAD_ERR_EOF,
    FM_THREAD_ERR_INVALID,
    FM_THREAD_ERR_MEM,
} fm_thread_error_t;

typedef enum {
    FM_THREAD_ST_IDLE = 0,
    FM_THREAD_ST_RUNNING,
} fm_thread_state_t;

typedef enum {
    FM_THREAD_SIG_START = 0,
    FM_THREAD_SIG_EXIT,
} fm_thread_signal_t;

#define CTX_PRIV_DATA_SIZE 64
struct fm_thread_context {
    spsc_queue_t *in_pipe;
    spsc_queue_t *out_pipe;

    _Atomic fm_thread_state_t state;
    pthread_t tid;

    fm_thread_error_t (*fm_thread_init)(struct fm_thread_context *);
    fm_thread_error_t (*fm_thread_process)(struct fm_thread_context *);
    fm_thread_error_t (*fm_thread_destroy)(struct fm_thread_context *);

    uint8_t priv_data[CTX_PRIV_DATA_SIZE];
    size_t priv_data_size;
} __attribute__((aligned(128)));
typedef struct fm_thread_context fm_thread_context_t;

pthread_t fm_thread_create(
    int core_id,
    int prio,
    fm_thread_context_t *thread_ctx
);
