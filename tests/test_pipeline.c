#include "fm_pipeline.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(expr)                                                    \
    do {                                                               \
        if(!(expr)) {                                                  \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); \
            abort();                                                   \
        }                                                              \
    } while(0)

#define INPUT_COUNT 12003
#define BLOCK_SIZE 257

typedef enum {
    NORMAL,
    EMPTY,
    SOURCE_OPEN_ERROR,
    SOURCE_READ_ERROR,
    SINK_OPEN_ERROR,
    SINK_WRITE_ERROR,
    SINK_DRAIN_ERROR,
    DSP_INIT_ERROR,
    DSP_BAD_INPUT,
    START_TIMEOUT,
    CANCEL_READ,
    CANCEL_WRITE,
    CANCEL_DRAIN,
    CANCEL_INIT,
    CANCEL_BEFORE_START,
} mode_tst;

typedef struct {
    mode_tst mode;
    atomic_int stop_requested;
    unsigned source_opens, source_closes;
    unsigned sink_opens, sink_closes;
    size_t pos, written;
    float complex input[INPUT_COUNT];
    int16_t output[INPUT_COUNT];
} fixture_t;

static int fail_create = -1;
static int create_count;

int __real_pthread_create(pthread_t *, const pthread_attr_t *, void *(*) (void *), void *);

int __wrap_pthread_create(
    pthread_t *thread,
    const pthread_attr_t *attr,
    void *(*entry)(void *),
    void *arg
) {
    if(create_count++ == fail_create) {
        return EAGAIN;
    }
    return __real_pthread_create(thread, attr, entry, arg);
}

static void cancel(fixture_t *fixture) {
    atomic_store(&fixture->stop_requested, 1);
}

static void delay_ms(unsigned ms) {
    struct timespec remaining = {
        .tv_sec = ms / 1000,
        .tv_nsec = (ms % 1000) * 1000000L
    };
    while(nanosleep(&remaining, &remaining) < 0) {
        CHECK(errno == EINTR);
    }
}

static int64_t monotonic_ms(void) {
    struct timespec now;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &now) == 0);
    return (int64_t) now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static fm_sdr_rcvr_err_t source_open(
    void *data,
    const fm_sdr_rcvr_open_params_t *params
) {
    fixture_t *fixture = data;
    (void) params;
    ++fixture->source_opens;
    if(fixture->mode == START_TIMEOUT) {
        delay_ms(FM_PIPELINE_START_TIMEOUT_MS + 200);
    } else if(fixture->mode == CANCEL_INIT) {
        cancel(fixture);
        delay_ms(50);
    }
    return fixture->mode == SOURCE_OPEN_ERROR ? FM_SDR_RCVR_ERR_IO
                                              : FM_SDR_RCVR_ERR_OK;
}

static ssize_t source_read(void *data, float complex *samples, size_t count) {
    fixture_t *fixture = data;
    if(fixture->mode == CANCEL_READ || fixture->mode == SINK_OPEN_ERROR) {
        if(fixture->mode == CANCEL_READ) {
            cancel(fixture);
        }
        delay_ms(5);
        return -FM_SDR_RCVR_ERR_TIMEOUT;
    }
    if(fixture->mode == SOURCE_READ_ERROR && fixture->pos >= BLOCK_SIZE) {
        return -FM_SDR_RCVR_ERR_IO;
    }
    if(fixture->mode == EMPTY || fixture->mode == CANCEL_DRAIN) {
        return 0;
    }
    if(count > INPUT_COUNT - fixture->pos) {
        count = INPUT_COUNT - fixture->pos;
    }
    memcpy(samples, fixture->input + fixture->pos, count * sizeof(*samples));
    fixture->pos += count;
    return (ssize_t) count;
}

static fm_sdr_rcvr_err_t source_close(void *data) {
    fixture_t *fixture = data;
    ++fixture->source_closes;
    return FM_SDR_RCVR_ERR_OK;
}

static fm_pcm_sink_err_t sink_open(
    void *data,
    const fm_pcm_sink_open_params_t *params
) {
    fixture_t *fixture = data;
    (void) params;
    ++fixture->sink_opens;
    return fixture->mode == SINK_OPEN_ERROR ? FM_PCM_SINK_ERR_IO
                                            : FM_PCM_SINK_ERR_OK;
}

static ssize_t sink_write(void *data, const int16_t *samples, size_t count) {
    fixture_t *fixture = data;
    if(fixture->mode == CANCEL_WRITE) {
        cancel(fixture);
        delay_ms(5);
        return -FM_PCM_SINK_ERR_TIMEOUT;
    }
    if(fixture->mode == SINK_WRITE_ERROR) {
        return -FM_PCM_SINK_ERR_IO;
    }
    if(count > 7) {
        count = 7;
    }
    CHECK(fixture->written + count <= INPUT_COUNT);
    memcpy(
        fixture->output + fixture->written,
        samples,
        count * sizeof(*samples)
    );
    fixture->written += count;
    return (ssize_t) count;
}

static fm_pcm_sink_err_t sink_drain(void *data) {
    fixture_t *fixture = data;
    if(fixture->mode == CANCEL_DRAIN) {
        cancel(fixture);
        delay_ms(5);
        return FM_PCM_SINK_ERR_TIMEOUT;
    }
    return fixture->mode == SINK_DRAIN_ERROR ? FM_PCM_SINK_ERR_IO
                                             : FM_PCM_SINK_ERR_OK;
}

static fm_pcm_sink_err_t sink_close(void *data) {
    fixture_t *fixture = data;
    ++fixture->sink_closes;
    return FM_PCM_SINK_ERR_OK;
}

static const fm_sdr_rcvr_ops_t source_ops = {
    .open = source_open,
    .read = source_read,
    .close = source_close
};
static const fm_pcm_sink_ops_t sink_ops = {
    .open = sink_open,
    .write = sink_write,
    .drain = sink_drain,
    .close = sink_close
};

static void test_pipeline(mode_tst mode, int fail_at) {
    fixture_t *fixture = calloc(1, sizeof(*fixture));
    CHECK(fixture);
    fixture->mode = mode;
    atomic_init(&fixture->stop_requested, mode == CANCEL_BEFORE_START);
    for(size_t i = 0; i < INPUT_COUNT; ++i) {
        fixture->input[i] = cosf(i * 0.05f) + I * sinf(i * 0.05f);
    }
    if(mode == DSP_BAD_INPUT) {
        fixture->input[0] = NAN;
    }
    fm_rcvr_ctx_t source = {.ops = &source_ops, .dev_ctx = fixture};
    fm_sink_ctx_t sink = {
        .ops = &sink_ops,
        .dev_ctx = fixture,
        .open_params.sample_rate = 48000
    };
    fm_pipeline_config_t config = {
        .source = &source,
        .sink = &sink,
        .dsp = {mode == DSP_INIT_ERROR ? 100000 : 800000, 48000, 75},
        .block_size = BLOCK_SIZE,
        .queue_size = 1,
        .stop_requested = &fixture->stop_requested
    };
    fail_create = fail_at;
    create_count = 0;
    fm_pipeline_result_t result;
    int64_t start = monotonic_ms();
    fm_pipeline_error_t status = fm_pipeline_run(&config, &result);
    if(fail_at >= 0) {
        CHECK(status == FM_PIPELINE_SYSTEM && result.system_error == EAGAIN);
    } else if(mode == NORMAL || mode == EMPTY) {
        CHECK(status == FM_PIPELINE_OK);
        CHECK(result.source == FM_THREAD_ERR_EOF);
        CHECK(result.dsp == FM_THREAD_ERR_EOF);
        CHECK(result.sink == FM_THREAD_ERR_EOF);
        if(mode == NORMAL) {
            fm_dsp_t decoder = {0};
            CHECK(fm_dsp_init(&decoder, &config.dsp, INPUT_COUNT) == FM_DSP_OK);
            int16_t expected[INPUT_COUNT];
            size_t count;
            CHECK(
                fm_dsp_process(
                    &decoder,
                    fixture->input,
                    INPUT_COUNT,
                    expected,
                    INPUT_COUNT,
                    &count
                )
                == FM_DSP_OK
            );
            CHECK(count == fixture->written);
            CHECK(
                memcmp(expected, fixture->output, count * sizeof(*expected))
                == 0
            );
            fm_dsp_destroy(&decoder);
        } else {
            CHECK(fixture->written == 0);
        }
    } else if(mode == START_TIMEOUT) {
        CHECK(status == FM_PIPELINE_TIMEOUT);
        CHECK(result.system_error == ETIMEDOUT);
        CHECK(result.source == FM_THREAD_ERR_STOPPED);
        CHECK(monotonic_ms() - start >= FM_PIPELINE_START_TIMEOUT_MS);
        CHECK(fixture->pos == 0);
    } else if(mode >= CANCEL_READ) {
        CHECK(status == FM_PIPELINE_STOPPED);
        if(mode == CANCEL_INIT) {
            CHECK(result.source == FM_THREAD_ERR_STOPPED);
            CHECK(fixture->pos == 0);
        } else if(mode == CANCEL_BEFORE_START) {
            CHECK(create_count == 0);
        }
    } else {
        CHECK(status == FM_PIPELINE_WORKER);
        if(mode == SOURCE_OPEN_ERROR || mode == SOURCE_READ_ERROR) {
            CHECK(source.last_error == FM_SDR_RCVR_ERR_IO);
        } else if(mode == DSP_INIT_ERROR || mode == DSP_BAD_INPUT) {
            CHECK(result.dsp_error == FM_DSP_INVALID);
        } else {
            CHECK(sink.last_error == FM_PCM_SINK_ERR_IO);
        }
    }
    CHECK(!source.rcv_buf && !source.opened && !sink.buffer && !sink.opened);
    CHECK(
        fixture->source_closes
        == (mode == SOURCE_OPEN_ERROR ? 0u : fixture->source_opens)
    );
    CHECK(
        fixture->sink_closes
        == (mode == SINK_OPEN_ERROR ? 0u : fixture->sink_opens)
    );
    free(fixture);
}

int main(void) {
    for(mode_tst mode = NORMAL; mode <= CANCEL_BEFORE_START; ++mode) {
#ifdef NDEBUG
        if(mode == DSP_BAD_INPUT) {
            continue;
        }
#endif
        test_pipeline(mode, -1);
    }
    for(int fail_at = 0; fail_at < FM_PIPELINE_THREAD_COUNT; ++fail_at) {
        test_pipeline(NORMAL, fail_at);
    }
    puts("Pipeline tests passed");
    return 0;
}
