#include "fm_pipeline.h"
#include "fm_dsp_thread.h"
#include <errno.h>
#include <time.h>

typedef enum {
    PIPELINE_SOURCE,
    PIPELINE_DSP,
    PIPELINE_SINK,
} pipeline_worker_t;

typedef struct {
    const fm_pipeline_config_t *config;
    fm_pipeline_result_t *result;
    fm_spsc_queue_t iq;
    fm_spsc_queue_t pcm;
    fm_dsp_thread_ctx_t dsp;
    fm_thread_context_t threads[FM_PIPELINE_THREAD_COUNT];
    fm_thread_error_t *results[FM_PIPELINE_THREAD_COUNT];
    fm_pipeline_error_t status;
    unsigned active;
} pipeline_t;

static void pipeline_stop(pipeline_t *pipeline) {
    for(unsigned i = 0; i < FM_PIPELINE_THREAD_COUNT; ++i) {
        fm_thread_stop(&pipeline->threads[i]);
    }
}

static fm_pipeline_error_t pipeline_init(
    pipeline_t *pipeline,
    const fm_pipeline_config_t *config,
    fm_pipeline_result_t *result
) {
    pipeline->config = config;
    pipeline->result = result;
    pipeline->results[PIPELINE_SOURCE] = &result->source;
    pipeline->results[PIPELINE_DSP] = &result->dsp;
    pipeline->results[PIPELINE_SINK] = &result->sink;
    fm_spsc_queue_error_t rc = fm_spsc_queue_init(
        &pipeline->iq,
        config->queue_size,
        config->block_size,
        sizeof(float complex)
    );
    if(rc == FM_SPSC_QUEUE_ERR_OK) {
        rc = fm_spsc_queue_init(
            &pipeline->pcm,
            config->queue_size,
            config->block_size,
            sizeof(int16_t)
        );
    }
    if(rc != FM_SPSC_QUEUE_ERR_OK) {
        return rc == FM_SPSC_QUEUE_ERR_NOMEM    ? FM_PIPELINE_NOMEM
               : rc == FM_SPSC_QUEUE_ERR_SYSTEM ? FM_PIPELINE_SYSTEM
                                                : FM_PIPELINE_INVALID;
    }
    pipeline->dsp.params = config->dsp;
    pipeline->dsp.monitor = config->monitor;
    pipeline->threads[PIPELINE_SOURCE] = (fm_thread_context_t
    ){.out_pipe = &pipeline->iq,
      .priv_data = config->source,
      .fm_thread_init = fm_rcvr_thread_init,
      .fm_thread_process = fm_rcvr_thread_process,
      .fm_thread_destroy = fm_rcvr_thread_destroy};
    pipeline->threads[PIPELINE_DSP] = (fm_thread_context_t
    ){.in_pipe = &pipeline->iq,
      .out_pipe = &pipeline->pcm,
      .priv_data = &pipeline->dsp,
      .fm_thread_init = fm_dsp_thread_init,
      .fm_thread_process = fm_dsp_thread_process,
      .fm_thread_destroy = fm_dsp_thread_destroy};
    pipeline->threads[PIPELINE_SINK] = (fm_thread_context_t
    ){.in_pipe = &pipeline->pcm,
      .priv_data = config->sink,
      .fm_thread_init = fm_sink_thread_init,
      .fm_thread_process = fm_sink_thread_process,
      .fm_thread_destroy = fm_sink_thread_destroy};
    return FM_PIPELINE_OK;
}

static bool pipeline_should_stop(pipeline_t *pipeline) {
    const fm_pipeline_config_t *config = pipeline->config;
    if(config->stop_requested && atomic_load(config->stop_requested)) {
        return true;
    }
    if(!config->monitor || !config->monitor->update) {
        return false;
    }
    fm_pipeline_snapshot_t snapshot = {
        .source = atomic_load(&pipeline->threads[PIPELINE_SOURCE].state),
        .dsp = atomic_load(&pipeline->threads[PIPELINE_DSP].state),
        .sink = atomic_load(&pipeline->threads[PIPELINE_SINK].state),
        .iq_count = fm_spsc_queue_count(&pipeline->iq),
        .pcm_count = fm_spsc_queue_count(&pipeline->pcm),
        .queue_size = config->queue_size
    };
    return config->monitor->update(config->monitor->ctx, &snapshot);
}

static void pipeline_check(pipeline_t *pipeline) {
    if(pipeline->status == FM_PIPELINE_OK && pipeline_should_stop(pipeline)) {
        pipeline->status = FM_PIPELINE_STOPPED;
        pipeline_stop(pipeline);
    }
    for(unsigned i = 0; i < FM_PIPELINE_THREAD_COUNT; ++i) {
        fm_thread_context_t *thread = &pipeline->threads[i];
        if(!thread->started
           || atomic_load(&thread->state) != FM_THREAD_ST_IDLE) {
            continue;
        }
        fm_thread_error_t rc = fm_thread_join(thread);
        *pipeline->results[i] = rc;
        --pipeline->active;
        if(rc != FM_THREAD_ERR_OK && rc != FM_THREAD_ERR_EOF
           && pipeline->status == FM_PIPELINE_OK) {
            pipeline->status = FM_PIPELINE_WORKER;
            pipeline_stop(pipeline);
        }
    }
}

static void pipeline_error(pipeline_t *pipeline, int error) {
    pipeline->result->system_error = error;
    pipeline->status =
        error == ETIMEDOUT ? FM_PIPELINE_TIMEOUT : FM_PIPELINE_SYSTEM;
    pipeline_stop(pipeline);
}

static void pipeline_pause(pipeline_t *pipeline) {
    const struct timespec interval = {
        .tv_nsec = FM_PIPELINE_CHECK_INTERVAL_MS * 1000000L
    };
    if(nanosleep(&interval, NULL) < 0 && errno != EINTR) {
        pipeline_error(pipeline, errno);
    }
}

static int64_t monotonic_ms(void) {
    struct timespec now;
    if(clock_gettime(CLOCK_MONOTONIC, &now) < 0) {
        return -1;
    }
    return (int64_t) now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static void pipeline_wait_ready(pipeline_t *pipeline, unsigned index) {
    int64_t start = monotonic_ms();
    if(start < 0) {
        pipeline_error(pipeline, errno);
        return;
    }
    for(;;) {
        pipeline_check(pipeline);
        if(pipeline->status != FM_PIPELINE_OK
           || atomic_load(&pipeline->threads[index].state)
                  != FM_THREAD_ST_STARTING) {
            return;
        }
        int64_t now = monotonic_ms();
        if(now < 0 || now - start >= FM_PIPELINE_START_TIMEOUT_MS) {
            pipeline_error(pipeline, now < 0 ? errno : ETIMEDOUT);
            return;
        }
        pipeline_pause(pipeline);
    }
}

static void pipeline_start(pipeline_t *pipeline) {
    for(int i = PIPELINE_SINK; i >= PIPELINE_SOURCE; --i) {
        pipeline_check(pipeline);
        if(pipeline->status != FM_PIPELINE_OK) {
            return;
        }
        int error = fm_thread_create(&pipeline->threads[i]);
        if(error) {
            pipeline_error(pipeline, error);
            return;
        }
        ++pipeline->active;
        pipeline_wait_ready(pipeline, (unsigned) i);
    }
}

static void pipeline_wait(pipeline_t *pipeline) {
    while(pipeline->active) {
        pipeline_check(pipeline);
        if(pipeline->active) {
            pipeline_pause(pipeline);
        }
    }
}

static void pipeline_destroy(pipeline_t *pipeline) {
    pipeline->result->dsp_error = pipeline->dsp.last_error;
    fm_spsc_queue_destroy(&pipeline->pcm);
    fm_spsc_queue_destroy(&pipeline->iq);
}

fm_pipeline_error_t fm_pipeline_run(
    const fm_pipeline_config_t *config,
    fm_pipeline_result_t *result
) {
    if(!result) {
        return FM_PIPELINE_INVALID;
    }
    *result = (fm_pipeline_result_t
    ){.source = FM_THREAD_ERR_INVALID,
      .dsp = FM_THREAD_ERR_INVALID,
      .sink = FM_THREAD_ERR_INVALID};
    if(!config || !config->source || !config->sink || !config->block_size
       || !config->queue_size
       || config->sink->open_params.sample_rate != config->dsp.audio_rate) {
        return FM_PIPELINE_INVALID;
    }
    pipeline_t pipeline = {0};
    pipeline.status = pipeline_init(&pipeline, config, result);
    if(pipeline.status == FM_PIPELINE_OK) {
        pipeline_start(&pipeline);
        pipeline_wait(&pipeline);
    }
    pipeline_destroy(&pipeline);
    return pipeline.status;
}
