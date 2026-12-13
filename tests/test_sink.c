#define _POSIX_C_SOURCE 200809L
#include "fm_alsa_sink.h"
#include "fm_sink.h"
#include "fm_wav_file_sink.h"
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CHECK(expr)                                                    \
    do {                                                               \
        if(!(expr)) {                                                  \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); \
            abort();                                                   \
        }                                                              \
    } while(0)

static fm_thread_context_t worker(fm_sink_ctx_t *sink, fm_spsc_queue_t *queue) {
    return (fm_thread_context_t
    ){.in_pipe = queue,
      .priv_data = sink,
      .fm_thread_init = fm_sink_thread_init,
      .fm_thread_process = fm_sink_thread_process,
      .fm_thread_destroy = fm_sink_thread_destroy};
}

static uint32_t get_u32(const uint8_t *bytes) {
    return (uint32_t) bytes[0] | (uint32_t) bytes[1] << 8
           | (uint32_t) bytes[2] << 16 | (uint32_t) bytes[3] << 24;
}

static void check_wav(const char *path, const int16_t *samples, size_t count) {
    FILE *file = fopen(path, "rb");
    CHECK(file);
    uint8_t header[44];
    CHECK(fread(header, 1, sizeof(header), file) == sizeof(header));
    CHECK(memcmp(header, "RIFF", 4) == 0);
    CHECK(get_u32(header + 4) == 36 + count * 2);
    CHECK(memcmp(header + 8, "WAVEfmt ", 8) == 0);
    CHECK(get_u32(header + 16) == 16);
    CHECK(header[20] == 1 && header[21] == 0);
    CHECK(header[22] == 1 && header[23] == 0);
    CHECK(get_u32(header + 24) == 48000);
    CHECK(get_u32(header + 28) == 96000);
    CHECK(header[32] == 2 && header[33] == 0);
    CHECK(header[34] == 16 && header[35] == 0);
    CHECK(memcmp(header + 36, "data", 4) == 0);
    CHECK(get_u32(header + 40) == count * 2);
    for(size_t i = 0; i < count; ++i) {
        uint16_t expected = (uint16_t) samples[i];
        CHECK(fgetc(file) == (expected & 255));
        CHECK(fgetc(file) == (expected >> 8));
    }
    CHECK(fgetc(file) == EOF && !ferror(file));
    CHECK(fclose(file) == 0);
}

static void test_wav(const char *path, bool empty) {
    int16_t samples[4097];
    for(size_t i = 0; i < 4097; ++i) {
        samples[i] = (int16_t) ((int) i - 2048);
    }
    samples[0] = INT16_MIN;
    samples[1] = INT16_MAX;
    fm_spsc_queue_t queue;
    CHECK(
        fm_spsc_queue_init(&queue, 1, 4097, sizeof(int16_t))
        == FM_SPSC_QUEUE_ERR_OK
    );
    fm_wav_file_sink_ctx_t wav = {0};
    fm_sink_ctx_t sink = {
        .open_params = {.target = path, .sample_rate = 48000},
        .ops = &fm_wav_file_sink_ops,
        .dev_ctx = &wav
    };
    fm_thread_context_t thread = worker(&sink, &queue);
    CHECK(fm_thread_create(&thread) == 0);
    if(!empty) {
        fm_samples_chunk_t block = {.samples = samples, .size = 4097};
        CHECK(fm_spsc_queue_produce(&queue, &block) == FM_SPSC_QUEUE_ERR_OK);
        block.size = 3;
        CHECK(fm_spsc_queue_produce(&queue, &block) == FM_SPSC_QUEUE_ERR_OK);
    }
    CHECK(fm_spsc_queue_close(&queue) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(fm_thread_join(&thread) == FM_THREAD_ERR_EOF);
    CHECK(sink.last_error == FM_PCM_SINK_ERR_OK);
    CHECK(!sink.opened && !sink.buffer && !wav.file);
    int16_t expected[4100];
    memcpy(expected, samples, sizeof(samples));
    memcpy(expected + 4097, samples, 3 * sizeof(*samples));
    check_wav(path, expected, empty ? 0 : 4100);
    CHECK(fm_spsc_queue_destroy(&queue) == FM_SPSC_QUEUE_ERR_OK);
}

static void test_wav_errors(const char *path) {
    fm_wav_file_sink_ctx_t wav = {0};
    fm_pcm_sink_open_params_t params = {.target = path, .sample_rate = 0};
    CHECK(fm_wav_file_sink_ops.open(&wav, &params) == FM_PCM_SINK_ERR_BAD_VAL);
    params.sample_rate = 48000;
    params.target = "/dev/full";
    CHECK(fm_wav_file_sink_ops.open(&wav, &params) == FM_PCM_SINK_ERR_IO);
    CHECK(!wav.file);
    params.target = path;
    CHECK(fm_wav_file_sink_ops.open(&wav, &params) == FM_PCM_SINK_ERR_OK);
    CHECK(fm_wav_file_sink_ops.open(&wav, &params) == FM_PCM_SINK_ERR_BAD_VAL);
    int16_t sample = 1;
    wav.data_bytes = UINT32_MAX - 37;
    CHECK(
        fm_wav_file_sink_ops.write(&wav, &sample, 1) == -FM_PCM_SINK_ERR_LIMIT
    );
    wav.data_bytes = 0;
    CHECK(fm_wav_file_sink_ops.close(&wav) == FM_PCM_SINK_ERR_OK);
    CHECK(fm_wav_file_sink_ops.close(&wav) == FM_PCM_SINK_ERR_OK);
    CHECK(
        fm_wav_file_sink_ops.write(&wav, &sample, 1) == -FM_PCM_SINK_ERR_BAD_VAL
    );
}

typedef enum {
    PARTIAL_WRITES,
    OPEN_ERROR,
    WRITE_ERROR,
    ZERO_WRITE,
    OVERSIZED_WRITE,
    DRAIN_ERROR,
    CLOSE_ERROR,
    STOP_EMPTY,
    STOP_WRITE,
    STOP_DRAIN,
} fake_mode_t;

typedef struct {
    fake_mode_t mode;
    pthread_mutex_t mutex;
    pthread_cond_t changed;
    unsigned opens;
    unsigned writes;
    unsigned drains;
    unsigned closes;
    size_t count;
    int16_t output[8];
} fake_sink_t;

static fm_pcm_sink_err_t fake_open(
    void *data,
    const fm_pcm_sink_open_params_t *params
) {
    fake_sink_t *fake = data;
    CHECK(params->sample_rate == 48000);
    CHECK(pthread_mutex_lock(&fake->mutex) == 0);
    ++fake->opens;
    CHECK(pthread_cond_signal(&fake->changed) == 0);
    CHECK(pthread_mutex_unlock(&fake->mutex) == 0);
    return fake->mode == OPEN_ERROR ? FM_PCM_SINK_ERR_IO : FM_PCM_SINK_ERR_OK;
}

static ssize_t fake_write(void *data, const int16_t *samples, size_t count) {
    fake_sink_t *fake = data;
    CHECK(pthread_mutex_lock(&fake->mutex) == 0);
    unsigned writes = ++fake->writes;
    CHECK(pthread_cond_signal(&fake->changed) == 0);
    CHECK(pthread_mutex_unlock(&fake->mutex) == 0);
    if(fake->mode == STOP_WRITE || writes == 1) {
        poll(NULL, 0, 5);
        return -FM_PCM_SINK_ERR_TIMEOUT;
    }
    if(fake->mode == WRITE_ERROR) {
        return -FM_PCM_SINK_ERR_IO;
    }
    if(fake->mode == ZERO_WRITE) {
        return 0;
    }
    if(fake->mode == OVERSIZED_WRITE) {
        return (ssize_t) count + 1;
    }
    if(count > 2) {
        count = 2;
    }
    CHECK(fake->count + count <= 8);
    memcpy(fake->output + fake->count, samples, count * sizeof(*samples));
    fake->count += count;
    return (ssize_t) count;
}

static fm_pcm_sink_err_t fake_drain(void *data) {
    fake_sink_t *fake = data;
    CHECK(pthread_mutex_lock(&fake->mutex) == 0);
    unsigned drains = ++fake->drains;
    CHECK(pthread_cond_signal(&fake->changed) == 0);
    CHECK(pthread_mutex_unlock(&fake->mutex) == 0);
    if(fake->mode == STOP_DRAIN || drains <= 2) {
        poll(NULL, 0, 5);
        return FM_PCM_SINK_ERR_TIMEOUT;
    }
    return fake->mode == DRAIN_ERROR ? FM_PCM_SINK_ERR_IO : FM_PCM_SINK_ERR_OK;
}

static fm_pcm_sink_err_t fake_close(void *data) {
    fake_sink_t *fake = data;
    ++fake->closes;
    return fake->mode == CLOSE_ERROR ? FM_PCM_SINK_ERR_IO : FM_PCM_SINK_ERR_OK;
}

static const fm_pcm_sink_ops_t fake_ops = {
    .open = fake_open,
    .write = fake_write,
    .drain = fake_drain,
    .close = fake_close
};

static void test_fake(fake_mode_t mode) {
    fake_sink_t fake = {.mode = mode};
    CHECK(pthread_mutex_init(&fake.mutex, NULL) == 0);
    CHECK(pthread_cond_init(&fake.changed, NULL) == 0);
    fm_spsc_queue_t queue;
    CHECK(
        fm_spsc_queue_init(&queue, 1, 8, sizeof(int16_t))
        == FM_SPSC_QUEUE_ERR_OK
    );
    int16_t samples[] = {INT16_MIN, 0, INT16_MAX, -1, 123, -456, 7};
    fm_samples_chunk_t block = {.samples = samples, .size = 7};
    if(mode != STOP_EMPTY) {
        CHECK(fm_spsc_queue_produce(&queue, &block) == FM_SPSC_QUEUE_ERR_OK);
        CHECK(fm_spsc_queue_close(&queue) == FM_SPSC_QUEUE_ERR_OK);
    }
    fm_sink_ctx_t sink = {
        .open_params.sample_rate = 48000,
        .ops = &fake_ops,
        .dev_ctx = &fake
    };
    fm_thread_context_t thread = worker(&sink, &queue);
    CHECK(fm_thread_create(&thread) == 0);
    bool stopped = mode >= STOP_EMPTY;
    if(stopped) {
        CHECK(pthread_mutex_lock(&fake.mutex) == 0);
        while((mode == STOP_EMPTY && !fake.opens)
              || (mode == STOP_WRITE && !fake.writes)
              || (mode == STOP_DRAIN && !fake.drains)) {
            CHECK(pthread_cond_wait(&fake.changed, &fake.mutex) == 0);
        }
        CHECK(pthread_mutex_unlock(&fake.mutex) == 0);
        fm_thread_stop(&thread);
    }
    fm_thread_error_t result = fm_thread_join(&thread);
    if(stopped) {
        CHECK(result == FM_THREAD_ERR_STOPPED);
    } else if(mode == PARTIAL_WRITES) {
        CHECK(result == FM_THREAD_ERR_EOF);
        CHECK(fake.count == 7);
        CHECK(memcmp(fake.output, samples, sizeof(samples)) == 0);
        CHECK(fake.drains == 3);
    } else {
        CHECK(
            result
            == (mode == OPEN_ERROR ? FM_THREAD_ERR_INIT : FM_THREAD_ERR_IO)
        );
        CHECK(
            sink.last_error
            == (mode == ZERO_WRITE || mode == OVERSIZED_WRITE
                    ? FM_PCM_SINK_ERR_BAD_VAL
                    : FM_PCM_SINK_ERR_IO)
        );
    }
    if(mode != PARTIAL_WRITES) {
        CHECK(
            fm_spsc_queue_consume(&queue, &block, 7)
            == FM_SPSC_QUEUE_ERR_ABORTED
        );
    }
    CHECK(fake.closes == (mode == OPEN_ERROR ? 0u : 1u));
    CHECK(!sink.opened && !sink.buffer);
    CHECK(fm_spsc_queue_destroy(&queue) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(pthread_cond_destroy(&fake.changed) == 0);
    CHECK(pthread_mutex_destroy(&fake.mutex) == 0);
}

static void test_alsa_null(void) {
    fm_alsa_sink_ctx_t alsa = {0};
    fm_sink_ctx_t sink = {
        .open_params = {.target = "null", .sample_rate = 48000},
        .ops = &fm_alsa_sink_ops,
        .dev_ctx = &alsa
    };
    fm_spsc_queue_t queue;
    CHECK(
        fm_spsc_queue_init(&queue, 1, 480, sizeof(int16_t))
        == FM_SPSC_QUEUE_ERR_OK
    );
    fm_thread_context_t thread = worker(&sink, &queue);
    CHECK(fm_thread_create(&thread) == 0);
    int16_t samples[480] = {0};
    fm_samples_chunk_t block = {.samples = samples, .size = 480};
    CHECK(fm_spsc_queue_produce(&queue, &block) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(fm_spsc_queue_close(&queue) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(fm_thread_join(&thread) == FM_THREAD_ERR_EOF);
    CHECK(!alsa.pcm && !alsa.underruns && !alsa.last_alsa_error);
    CHECK(fm_spsc_queue_destroy(&queue) == FM_SPSC_QUEUE_ERR_OK);
}

int main(void) {
    char path[] = "sink-test-XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0);
    CHECK(close(fd) == 0);
    test_wav(path, false);
    test_wav(path, true);
    test_wav_errors(path);
    CHECK(unlink(path) == 0);
    for(fake_mode_t mode = PARTIAL_WRITES; mode <= STOP_DRAIN; ++mode) {
        test_fake(mode);
    }
    test_alsa_null();
    puts("Sink tests passed");
    return 0;
}
