#pragma once

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

struct samples_chunk {
    void *samples;
    ssize_t size; /**< Element count. */
};
typedef struct samples_chunk samples_chunk_t;

typedef enum {
    SPSC_QUEUE_OPEN,
    SPSC_QUEUE_CLOSED,
    SPSC_QUEUE_ABORTED,
} spsc_queue_state_t;

/**
 * @brief Blocking queue for one producer and one consumer.
 * @note No copying, direct field mutation, or pthread_cancel.
 */
struct spsc_queue {
    samples_chunk_t *queue;
    uint32_t queue_size;
    uint32_t chunk_size_max;
    size_t element_size;
    uint32_t tail;
    uint32_t head;
    uint32_t count;
    spsc_queue_state_t state;
    pthread_mutex_t mutex;
    pthread_cond_t not_empty;
    pthread_cond_t not_full;
};
typedef struct spsc_queue spsc_queue_t;

typedef enum {
    SPSC_QUEUE_ERR_OK = 0,
    SPSC_QUEUE_ERR_NOMEM,
    SPSC_QUEUE_ERR_INVALID_ARGS,
    SPSC_QUEUE_ERR_SYSTEM,
    SPSC_QUEUE_ERR_CLOSED, /**< Write closed or read drained. */
    SPSC_QUEUE_ERR_ABORTED,
    SPSC_QUEUE_ERR_BUFFER_TOO_SMALL,
} spsc_queue_error_t;

/**
 * @brief Allocate queue slots and initialize synchronization.
 * @param queue Uninitialized or destroyed queue.
 * @param queue_size Slot count.
 * @param chunk_size_max Maximum elements per block.
 * @param element_size Bytes per element.
 */
spsc_queue_error_t spsc_queue_init(
    spsc_queue_t *queue,
    uint32_t queue_size,
    uint32_t chunk_size_max,
    size_t element_size
);

/**
 * @brief Release queue resources.
 * @param queue Initialized, failed-init, or destroyed queue.
 * @pre All queue users have stopped.
 */
spsc_queue_error_t spsc_queue_destroy(spsc_queue_t *queue);

/**
 * @brief Wait for space and copy one block.
 * @param queue Initialized queue.
 * @param samples Nonempty input block, owned by caller.
 */
spsc_queue_error_t spsc_queue_produce(
    spsc_queue_t *queue,
    const samples_chunk_t *samples
);

/**
 * @brief Wait for data and copy one block.
 * @param queue Initialized queue.
 * @param samples Output buffer; size is zero on error.
 * @param capacity Output capacity in elements.
 * @retval SPSC_QUEUE_ERR_BUFFER_TOO_SMALL Block remains queued.
 */
spsc_queue_error_t spsc_queue_consume(
    spsc_queue_t *queue,
    samples_chunk_t *samples,
    size_t capacity
);

/**
 * @brief Close writes and wake waiters, allowing reads to drain.
 * @param queue Initialized queue.
 * @pre Called outside signal handlers.
 */
spsc_queue_error_t spsc_queue_close(spsc_queue_t *queue);

/**
 * @brief Stop reads and writes and wake waiters, overriding close.
 * @param queue Initialized queue.
 * @pre Called outside signal handlers.
 */
spsc_queue_error_t spsc_queue_abort(spsc_queue_t *queue);
