#define _GNU_SOURCE

#include <unistd.h>
#include <stdio.h>
#include "fm_thread.h"

static void *thread_handler(void *data) {
    fm_thread_context_t *ctx = (fm_thread_context_t *) data;
    fm_thread_error_t rc = ctx->fm_thread_init(ctx);

    while(rc < FM_THREAD_ERR_CRIT
          && atomic_load_explicit(&ctx->state, memory_order_relaxed)
                 == FM_THREAD_ST_RUNNING) {
        rc = ctx->fm_thread_process(ctx);
        if(rc != FM_THREAD_ERR_OK) {
            printf(
                "%s: %d error\n",
                (rc < FM_THREAD_ERR_WARN   ? "INFO"
                 : rc > FM_THREAD_ERR_CRIT ? "CRIT"
                                           : "WARN"),
                rc
            );
        }
    }

    atomic_store_explicit(&ctx->state, FM_THREAD_ST_IDLE, memory_order_relaxed);

    return (void *) ctx->fm_thread_destroy(ctx);
}

pthread_t fm_thread_create(
    int core_id,
    int prio,
    fm_thread_context_t *thread_ctx
) {
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setschedpolicy(&attr, SCHED_RR);

    atomic_store_explicit(
        &thread_ctx->state,
        FM_THREAD_ST_RUNNING,
        memory_order_relaxed
    );

    pthread_t tid;
    int rc = pthread_create(&tid, &attr, thread_handler, (void *) thread_ctx);
    if(rc) {
        pthread_attr_destroy(&attr);
        printf("error %d in %s\n", rc, __func__);
        return 0;
    }

    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(0, &cpuset);
    rc = pthread_setaffinity_np(tid, sizeof(cpu_set_t), &cpuset);
    if(rc) {
        atomic_store_explicit(
            &thread_ctx->state,
            FM_THREAD_ST_IDLE,
            memory_order_relaxed
        );
        perror("pthread_setaffinity_np");
        return 0;
    }

    thread_ctx->tid = tid;
    pthread_attr_destroy(&attr);
    return tid;
}
