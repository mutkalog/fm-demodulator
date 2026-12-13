#define _POSIX_C_SOURCE 200809L
#include "fm_spsc_q.h"
#include <complex.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/** @brief Check a condition even with NDEBUG. */
#define CHECK(expr)                                                    \
    do {                                                               \
        if(!(expr)) {                                                  \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); \
            abort();                                                   \
        }                                                              \
    } while(0)

static void test_blocks(void) {
    fm_spsc_queue_t queue;
    CHECK(
        fm_spsc_queue_init(&queue, 3, 5, sizeof(float complex))
        == FM_SPSC_QUEUE_ERR_OK
    );
    float complex
        input[] = {1 + 2 * I, -3 + 4 * I, 5 - 6 * I, 7 + 8 * I, -9 * I};
    float complex output[6] = {0};
    output[5] = 123 + 456 * I;
    fm_samples_chunk_t in = {.samples = input, .size = 5};
    fm_samples_chunk_t out = {.samples = output};
    CHECK(fm_spsc_queue_produce(&queue, &in) == FM_SPSC_QUEUE_ERR_OK);
    input[0] = 99;
    CHECK(
        fm_spsc_queue_consume(&queue, &out, 4)
        == FM_SPSC_QUEUE_ERR_BUFFER_TOO_SMALL
    );
    CHECK(out.size == 0);
    CHECK(fm_spsc_queue_consume(&queue, &out, 5) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(out.size == 5);
    CHECK(output[0] == 1 + 2 * I);
    CHECK(memcmp(output + 1, input + 1, 4 * sizeof(*input)) == 0);
    CHECK(output[5] == 123 + 456 * I);

    for(int round = 0; round < 20; ++round) {
        for(int n = 1; n <= 3; ++n) {
            in.size = n;
            CHECK(fm_spsc_queue_produce(&queue, &in) == FM_SPSC_QUEUE_ERR_OK);
        }
        for(int n = 1; n <= 3; ++n) {
            CHECK(
                fm_spsc_queue_consume(&queue, &out, 5) == FM_SPSC_QUEUE_ERR_OK
            );
            CHECK(out.size == n);
            CHECK(memcmp(input, output, n * sizeof(*input)) == 0);
        }
    }
    CHECK(fm_spsc_queue_produce(&queue, &in) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(fm_spsc_queue_close(&queue) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(fm_spsc_queue_close(&queue) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(fm_spsc_queue_produce(&queue, &in) == FM_SPSC_QUEUE_ERR_CLOSED);
    CHECK(fm_spsc_queue_consume(&queue, &out, 5) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(fm_spsc_queue_consume(&queue, &out, 5) == FM_SPSC_QUEUE_ERR_CLOSED);
    CHECK(out.size == 0);
    CHECK(fm_spsc_queue_destroy(&queue) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(fm_spsc_queue_destroy(&queue) == FM_SPSC_QUEUE_ERR_OK);
}

static void test_validation_and_abort(void) {
    fm_spsc_queue_t queue;
    CHECK(fm_spsc_queue_init(NULL, 1, 1, 1) == FM_SPSC_QUEUE_ERR_INVALID_ARGS);
    CHECK(
        fm_spsc_queue_init(&queue, 0, 1, 1) == FM_SPSC_QUEUE_ERR_INVALID_ARGS
    );
    CHECK(fm_spsc_queue_destroy(&queue) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(
        fm_spsc_queue_init(&queue, 1, 0, 1) == FM_SPSC_QUEUE_ERR_INVALID_ARGS
    );
    CHECK(
        fm_spsc_queue_init(&queue, 1, 1, 0) == FM_SPSC_QUEUE_ERR_INVALID_ARGS
    );
    CHECK(
        fm_spsc_queue_init(&queue, 1, 2, SIZE_MAX)
        == FM_SPSC_QUEUE_ERR_INVALID_ARGS
    );
    CHECK(fm_spsc_queue_destroy(&queue) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(
        fm_spsc_queue_init(&queue, 1, 2, sizeof(int16_t))
        == FM_SPSC_QUEUE_ERR_OK
    );
    int16_t pcm[] = {-32768, 32767};
    fm_samples_chunk_t block = {.samples = pcm, .size = -1};
    CHECK(
        fm_spsc_queue_produce(&queue, &block) == FM_SPSC_QUEUE_ERR_INVALID_ARGS
    );
    block.size = 0;
    CHECK(
        fm_spsc_queue_produce(&queue, &block) == FM_SPSC_QUEUE_ERR_INVALID_ARGS
    );
    block.size = 3;
    CHECK(
        fm_spsc_queue_produce(&queue, &block) == FM_SPSC_QUEUE_ERR_INVALID_ARGS
    );
    block.size = 2;
    CHECK(
        fm_spsc_queue_produce(&queue, NULL) == FM_SPSC_QUEUE_ERR_INVALID_ARGS
    );
    CHECK(
        fm_spsc_queue_consume(&queue, &block, 0)
        == FM_SPSC_QUEUE_ERR_INVALID_ARGS
    );
    block.size = 2;
    CHECK(fm_spsc_queue_produce(&queue, &block) == FM_SPSC_QUEUE_ERR_OK);
    int16_t output[2];
    fm_samples_chunk_t out = {.samples = output};
    CHECK(fm_spsc_queue_consume(&queue, &out, 2) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(out.size == 2 && memcmp(pcm, output, sizeof(pcm)) == 0);
    CHECK(fm_spsc_queue_produce(&queue, &block) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(fm_spsc_queue_close(&queue) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(fm_spsc_queue_abort(&queue) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(fm_spsc_queue_abort(&queue) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(fm_spsc_queue_close(&queue) == FM_SPSC_QUEUE_ERR_OK);
    CHECK(fm_spsc_queue_consume(&queue, &out, 2) == FM_SPSC_QUEUE_ERR_ABORTED);
    CHECK(out.size == 0);
    CHECK(fm_spsc_queue_produce(&queue, &block) == FM_SPSC_QUEUE_ERR_ABORTED);
    CHECK(fm_spsc_queue_destroy(&queue) == FM_SPSC_QUEUE_ERR_OK);
}

struct operation {
    fm_spsc_queue_t *queue;
    bool producer;
    pthread_mutex_t mutex;
    pthread_cond_t changed;
    bool started;
    bool done;
    fm_spsc_queue_error_t result;
    int value;
};

static void *run_operation(void *arg) {
    struct operation *op = arg;
    CHECK(pthread_mutex_lock(&op->mutex) == 0);
    op->started = true;
    CHECK(pthread_cond_signal(&op->changed) == 0);
    CHECK(pthread_mutex_unlock(&op->mutex) == 0);

    fm_samples_chunk_t block = {.samples = &op->value, .size = 1};
    op->result = op->producer ? fm_spsc_queue_produce(op->queue, &block)
                              : fm_spsc_queue_consume(op->queue, &block, 1);

    CHECK(pthread_mutex_lock(&op->mutex) == 0);
    op->done = true;
    CHECK(pthread_cond_signal(&op->changed) == 0);
    CHECK(pthread_mutex_unlock(&op->mutex) == 0);
    return NULL;
}

/**
 * @brief Check that an operation stays pending for 50 ms.
 * @param op Worker operation.
 */
static void check_waiting(struct operation *op) {
    CHECK(pthread_mutex_lock(&op->mutex) == 0);
    while(!op->started) {
        CHECK(pthread_cond_wait(&op->changed, &op->mutex) == 0);
    }
    struct timespec deadline;
    CHECK(clock_gettime(CLOCK_REALTIME, &deadline) == 0);
    deadline.tv_nsec += 50000000;
    if(deadline.tv_nsec >= 1000000000) {
        ++deadline.tv_sec;
        deadline.tv_nsec -= 1000000000;
    }
    int rc = 0;
    while(!op->done && rc != ETIMEDOUT) {
        rc = pthread_cond_timedwait(&op->changed, &op->mutex, &deadline);
        CHECK(rc == 0 || rc == ETIMEDOUT);
    }
    CHECK(!op->done);
    CHECK(pthread_mutex_unlock(&op->mutex) == 0);
}

/**
 * @brief Check waiter wakeup.
 * @param producer Test writer if true, reader otherwise.
 * @param action Peer progress (0), close (1), or abort (2).
 */
static void test_waiters(bool producer, int action) {
    fm_spsc_queue_t queue;
    CHECK(
        fm_spsc_queue_init(&queue, 1, 1, sizeof(int)) == FM_SPSC_QUEUE_ERR_OK
    );
    int value = 42;
    fm_samples_chunk_t block = {.samples = &value, .size = 1};
    if(producer) {
        CHECK(fm_spsc_queue_produce(&queue, &block) == FM_SPSC_QUEUE_ERR_OK);
    }
    struct operation op = {.queue = &queue, .producer = producer, .value = 73};
    CHECK(pthread_mutex_init(&op.mutex, NULL) == 0);
    CHECK(pthread_cond_init(&op.changed, NULL) == 0);
    pthread_t thread;
    CHECK(pthread_create(&thread, NULL, run_operation, &op) == 0);
    check_waiting(&op);

    if(action == 1) {
        CHECK(fm_spsc_queue_close(&queue) == FM_SPSC_QUEUE_ERR_OK);
    } else if(action == 2) {
        CHECK(fm_spsc_queue_abort(&queue) == FM_SPSC_QUEUE_ERR_OK);
    } else if(producer) {
        CHECK(fm_spsc_queue_consume(&queue, &block, 1) == FM_SPSC_QUEUE_ERR_OK);
        CHECK(value == 42);
    } else {
        CHECK(fm_spsc_queue_produce(&queue, &block) == FM_SPSC_QUEUE_ERR_OK);
    }
    CHECK(pthread_join(thread, NULL) == 0);
    CHECK(
        op.result
        == (action == 1   ? FM_SPSC_QUEUE_ERR_CLOSED
            : action == 2 ? FM_SPSC_QUEUE_ERR_ABORTED
                          : FM_SPSC_QUEUE_ERR_OK)
    );
    if(action == 0) {
        if(producer) {
            CHECK(
                fm_spsc_queue_consume(&queue, &block, 1) == FM_SPSC_QUEUE_ERR_OK
            );
            CHECK(value == 73);
        } else {
            CHECK(op.value == 42);
        }
    }
    CHECK(pthread_cond_destroy(&op.changed) == 0);
    CHECK(pthread_mutex_destroy(&op.mutex) == 0);
    CHECK(fm_spsc_queue_destroy(&queue) == FM_SPSC_QUEUE_ERR_OK);
}

#define BLOCKS 10000
#define ELEMENTS 17

static void *stream_producer(void *arg) {
    fm_spsc_queue_t *queue = arg;
    uint64_t values[ELEMENTS];
    fm_samples_chunk_t block = {.samples = values};
    for(unsigned i = 0; i < BLOCKS; ++i) {
        block.size = i % ELEMENTS + 1;
        for(ssize_t j = 0; j < block.size; ++j) {
            values[j] = (uint64_t) i << 32 | (uint64_t) j;
        }
        CHECK(fm_spsc_queue_produce(queue, &block) == FM_SPSC_QUEUE_ERR_OK);
    }
    CHECK(fm_spsc_queue_close(queue) == FM_SPSC_QUEUE_ERR_OK);
    return NULL;
}

static void test_stream(void) {
    fm_spsc_queue_t queue;
    CHECK(
        fm_spsc_queue_init(&queue, 3, ELEMENTS, sizeof(uint64_t))
        == FM_SPSC_QUEUE_ERR_OK
    );
    pthread_t producer;
    CHECK(pthread_create(&producer, NULL, stream_producer, &queue) == 0);
    uint64_t values[ELEMENTS];
    fm_samples_chunk_t block = {.samples = values};
    for(unsigned i = 0; i < BLOCKS; ++i) {
        CHECK(
            fm_spsc_queue_consume(&queue, &block, ELEMENTS)
            == FM_SPSC_QUEUE_ERR_OK
        );
        CHECK(block.size == i % ELEMENTS + 1);
        for(ssize_t j = 0; j < block.size; ++j) {
            CHECK(values[j] == ((uint64_t) i << 32 | (uint64_t) j));
        }
    }
    CHECK(
        fm_spsc_queue_consume(&queue, &block, ELEMENTS)
        == FM_SPSC_QUEUE_ERR_CLOSED
    );
    CHECK(pthread_join(producer, NULL) == 0);
    CHECK(fm_spsc_queue_destroy(&queue) == FM_SPSC_QUEUE_ERR_OK);
}

int main(void) {
    test_blocks();
    test_validation_and_abort();
    for(int action = 0; action < 3; ++action) {
        test_waiters(false, action);
        test_waiters(true, action);
    }
    test_stream();
    puts("Queue tests passed");
    return 0;
}
