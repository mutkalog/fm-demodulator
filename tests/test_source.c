#define _POSIX_C_SOURCE 200809L
#include "fm_receiver.h"
#include "fm_iq_file_dev.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define CHECK(expr)                                                    \
    do {                                                               \
        if(!(expr)) {                                                  \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); \
            abort();                                                   \
        }                                                              \
    } while(0)

static const float complex
    input[] = {1 + 2 * I, -3 + 4 * I, 5 - 6 * I, -7 - 8 * I, 9 + 10 * I};

static fm_sdr_rcvr_open_params_t file_params(const char *path) {
    return (fm_sdr_rcvr_open_params_t
    ){.dev_type = FM_SDR_RCVR_TYPE_FILE,
      .file_open_params.iq_file = path,
      .file_open_params.sample_size = sizeof(float complex)};
}

static fm_thread_context_t worker(
    fm_rcvr_ctx_t *source,
    fm_spsc_queue_t *queue
) {
    return (fm_thread_context_t
    ){.out_pipe = queue,
      .priv_data = source,
      .fm_thread_init = fm_rcvr_thread_init,
      .fm_thread_process = fm_rcvr_thread_process,
      .fm_thread_destroy = fm_rcvr_thread_destroy};
}

static void write_file(const char *path, size_t size) {
    FILE *file = fopen(path, "wb");
    CHECK(file);
    CHECK(fwrite(input, 1, size, file) == size);
    CHECK(fclose(file) == 0);
}

static void test_file(const char *path) {
    write_file(path, sizeof(input));
    fm_sdr_rcvr_open_params_t params = file_params(path);
    fm_iq_file_ctx_t a = {0}, b = {0};
    CHECK(fm_iq_file_ops.open(&a, &params) == FM_SDR_RCVR_ERR_OK);
    CHECK(fm_iq_file_ops.open(&b, &params) == FM_SDR_RCVR_ERR_OK);
    CHECK(fm_iq_file_ops.open(&a, &params) == FM_SDR_RCVR_ERR_BAD_VAL);
    float complex output[8];
    CHECK(fm_iq_file_ops.read(&a, output, 2) == 2);
    CHECK(memcmp(output, input, 2 * sizeof(*input)) == 0);
    CHECK(fm_iq_file_ops.read(&a, output, 8) == 3);
    CHECK(memcmp(output, input + 2, 3 * sizeof(*input)) == 0);
    CHECK(fm_iq_file_ops.read(&b, output, 8) == 5);
    CHECK(memcmp(output, input, sizeof(input)) == 0);
    CHECK(fm_iq_file_ops.read(&a, output, 8) == 0);
    CHECK(fm_iq_file_ops.read(&b, output, 8) == 0);
    CHECK(fm_iq_file_ops.close(&a) == FM_SDR_RCVR_ERR_OK);
    CHECK(fm_iq_file_ops.close(&b) == FM_SDR_RCVR_ERR_OK);
    CHECK(fm_iq_file_ops.close(&a) == FM_SDR_RCVR_ERR_OK);
    CHECK(!a.file && !b.file);
    CHECK(fm_iq_file_ops.read(&a, output, 8) == -FM_SDR_RCVR_ERR_BAD_VAL);

    params.file_open_params.sample_size = 2;
    CHECK(fm_iq_file_ops.open(&a, &params) == FM_SDR_RCVR_ERR_BAD_VAL);
    CHECK(!a.file);
    params = file_params(path);
    write_file(path, 0);
    CHECK(fm_iq_file_ops.open(&a, &params) == FM_SDR_RCVR_ERR_OK);
    CHECK(fm_iq_file_ops.read(&a, output, 8) == 0);
    CHECK(fm_iq_file_ops.close(&a) == FM_SDR_RCVR_ERR_OK);

    write_file(path, 2 * sizeof(*input) + 1);
    CHECK(fm_iq_file_ops.open(&a, &params) == FM_SDR_RCVR_ERR_OK);
    CHECK(fm_iq_file_ops.read(&a, output, 8) == 2);
    CHECK(fm_iq_file_ops.read(&a, output, 8) == -FM_SDR_RCVR_ERR_IO);
    CHECK(fm_iq_file_ops.close(&a) == FM_SDR_RCVR_ERR_OK);
}

static void test_file_worker(const char *path) {
    write_file(path, sizeof(input));
    fm_spsc_queue_t queue;
    CHECK(
        fm_spsc_queue_init(&queue, 1, 2, sizeof(float complex))
        == FM_SPSC_QUEUE_ERR_OK
    );
    fm_iq_file_ctx_t file = {0};
    fm_rcvr_ctx_t source = {
        .open_params = file_params(path),
        .ops = &fm_iq_file_ops,
        .dev_ctx = &file
    };
    fm_thread_context_t thread = worker(&source, &queue);
    CHECK(fm_thread_create(&thread) == 0);
    CHECK(fm_thread_create(&thread) == EBUSY);
    float complex output[2];
    fm_samples_chunk_t block = {.samples = output};
    size_t count = 0;
    fm_spsc_queue_error_t rc;
    while((rc = fm_spsc_queue_consume(&queue, &block, 2))
          == FM_SPSC_QUEUE_ERR_OK) {
        CHECK(count + (size_t) block.size <= 5);
        CHECK(memcmp(input + count, output, block.size * sizeof(*output)) == 0);
        count += (size_t) block.size;
    }
    CHECK(rc == FM_SPSC_QUEUE_ERR_CLOSED && count == 5);
    CHECK(fm_thread_join(&thread) == FM_THREAD_ERR_EOF);
    CHECK(!source.opened && !source.rcv_buf && !file.file);
    CHECK(source.last_error == FM_SDR_RCVR_ERR_OK);
    CHECK(fm_thread_join(&thread) == FM_THREAD_ERR_INVALID);
    CHECK(fm_spsc_queue_destroy(&queue) == FM_SPSC_QUEUE_ERR_OK);

    CHECK(unlink(path) == 0);
    CHECK(
        fm_spsc_queue_init(&queue, 1, 2, sizeof(float complex))
        == FM_SPSC_QUEUE_ERR_OK
    );
    CHECK(fm_thread_create(&thread) == 0);
    CHECK(
        fm_spsc_queue_consume(&queue, &block, 2) == FM_SPSC_QUEUE_ERR_ABORTED
    );
    CHECK(fm_thread_join(&thread) == FM_THREAD_ERR_INIT);
    CHECK(source.last_error == FM_SDR_RCVR_ERR_IO);
    CHECK(!source.opened && !source.rcv_buf && !file.file);
    CHECK(fm_spsc_queue_destroy(&queue) == FM_SPSC_QUEUE_ERR_OK);
}

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t changed;
    unsigned reads;
    unsigned opens;
    unsigned closes;
    bool timeout_only;
    bool endless;
    fm_sdr_rcvr_err_t open_error;
    fm_sdr_rcvr_err_t read_error;
    fm_sdr_rcvr_err_t close_error;
} fake_source_t;

static fm_sdr_rcvr_err_t fake_open(
    void *data,
    const fm_sdr_rcvr_open_params_t *params
) {
    fake_source_t *fake = data;
    (void) params;
    ++fake->opens;
    return fake->open_error;
}

static ssize_t fake_read(void *data, float complex *buf, size_t size) {
    fake_source_t *fake = data;
    CHECK(size >= 1);
    CHECK(pthread_mutex_lock(&fake->mutex) == 0);
    unsigned read = ++fake->reads;
    CHECK(pthread_cond_signal(&fake->changed) == 0);
    if(fake->timeout_only) {
        struct timespec deadline;
        CHECK(clock_gettime(CLOCK_REALTIME, &deadline) == 0);
        deadline.tv_nsec += 10000000;
        if(deadline.tv_nsec >= 1000000000) {
            ++deadline.tv_sec;
            deadline.tv_nsec -= 1000000000;
        }
        int rc =
            pthread_cond_timedwait(&fake->changed, &fake->mutex, &deadline);
        CHECK(rc == 0 || rc == ETIMEDOUT);
    }
    CHECK(pthread_mutex_unlock(&fake->mutex) == 0);
    if(fake->timeout_only || read == 1) {
        return -FM_SDR_RCVR_ERR_TIMEOUT;
    }
    if(fake->read_error) {
        return -(ssize_t) fake->read_error;
    }
    if(fake->endless || read == 2) {
        buf[0] = input[0];
        return 1;
    }
    return 0;
}

static fm_sdr_rcvr_err_t fake_close(void *data) {
    fake_source_t *fake = data;
    ++fake->closes;
    return fake->close_error;
}

static const fm_sdr_rcvr_ops_t fake_ops = {
    .open = fake_open,
    .read = fake_read,
    .close = fake_close
};

static void test_fake(int mode) {
    fake_source_t fake = {
        .timeout_only = mode == 1,
        .endless = mode == 2,
        .open_error = mode == 3 ? FM_SDR_RCVR_ERR_INIT : FM_SDR_RCVR_ERR_OK,
        .read_error = mode == 4   ? FM_SDR_RCVR_ERR_IO
                      : mode == 6 ? FM_SDR_RCVR_ERR_OVERFLOW
                                  : FM_SDR_RCVR_ERR_OK,
        .close_error = mode == 5 ? FM_SDR_RCVR_ERR_IO : FM_SDR_RCVR_ERR_OK
    };
    CHECK(pthread_mutex_init(&fake.mutex, NULL) == 0);
    CHECK(pthread_cond_init(&fake.changed, NULL) == 0);
    fm_spsc_queue_t queue;
    CHECK(
        fm_spsc_queue_init(&queue, 1, 2, sizeof(float complex))
        == FM_SPSC_QUEUE_ERR_OK
    );
    fm_rcvr_ctx_t source = {.ops = &fake_ops, .dev_ctx = &fake};
    fm_thread_context_t thread = worker(&source, &queue);
    CHECK(fm_thread_create(&thread) == 0);
    float complex output[2];
    fm_samples_chunk_t block = {.samples = output};

    if(mode == 1 || mode == 2) {
        CHECK(pthread_mutex_lock(&fake.mutex) == 0);
        while(fake.reads < (mode == 1 ? 1u : 3u)) {
            CHECK(pthread_cond_wait(&fake.changed, &fake.mutex) == 0);
        }
        CHECK(pthread_mutex_unlock(&fake.mutex) == 0);
        fm_thread_stop(&thread);
        fm_thread_stop(&thread);
        CHECK(fm_thread_join(&thread) == FM_THREAD_ERR_STOPPED);
        CHECK(
            fm_spsc_queue_consume(&queue, &block, 2)
            == FM_SPSC_QUEUE_ERR_ABORTED
        );
    } else if(mode == 0) {
        CHECK(fm_spsc_queue_consume(&queue, &block, 2) == FM_SPSC_QUEUE_ERR_OK);
        CHECK(block.size == 1 && output[0] == input[0]);
        CHECK(
            fm_spsc_queue_consume(&queue, &block, 2) == FM_SPSC_QUEUE_ERR_CLOSED
        );
        CHECK(fm_thread_join(&thread) == FM_THREAD_ERR_EOF);
        CHECK(fake.reads == 3);
    } else {
        fm_thread_error_t result = fm_thread_join(&thread);
        CHECK(result == (mode == 3 ? FM_THREAD_ERR_INIT : FM_THREAD_ERR_IO));
        CHECK(
            source.last_error
            == (mode == 3   ? FM_SDR_RCVR_ERR_INIT
                : mode == 6 ? FM_SDR_RCVR_ERR_OVERFLOW
                            : FM_SDR_RCVR_ERR_IO)
        );
        CHECK(
            fm_spsc_queue_consume(&queue, &block, 2)
            == FM_SPSC_QUEUE_ERR_ABORTED
        );
    }
    CHECK(fake.opens == 1);
    CHECK(fake.closes == (mode == 3 ? 0u : 1u));
    CHECK(!source.opened && !source.rcv_buf);
    CHECK(atomic_load(&thread.state) == FM_THREAD_ST_IDLE);
    CHECK(fm_spsc_queue_destroy(&queue) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(pthread_cond_destroy(&fake.changed) == 0);
    CHECK(pthread_mutex_destroy(&fake.mutex) == 0);
}

int main(void) {
    char path[] = "source-test-XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0);
    CHECK(close(fd) == 0);
    test_file(path);
    test_file_worker(path);
    for(int mode = 0; mode <= 6; ++mode) {
        test_fake(mode);
    }
    puts("Source tests passed");
    return 0;
}
