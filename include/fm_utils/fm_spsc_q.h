#pragma once

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

struct fm_samples_chunk {
    void *samples;
    ssize_t size; /**< Element count. */
};
typedef struct fm_samples_chunk fm_samples_chunk_t;

typedef enum {
    FM_SPSC_QUEUE_OPEN,
    FM_SPSC_QUEUE_CLOSED,
    FM_SPSC_QUEUE_ABORTED,
} fm_spsc_queue_state_t;

/**
 * @brief Blocking queue for one producer and one consumer.
 * @note No copying, direct field mutation, or pthread_cancel.
 */
struct fm_spsc_queue {
    fm_samples_chunk_t *queue;
    uint32_t queue_size;
    uint32_t chunk_size_max;
    size_t element_size;
    uint32_t tail;
    uint32_t head;
    uint32_t count;
    fm_spsc_queue_state_t state;
    pthread_mutex_t mutex;
    pthread_cond_t not_empty;
    pthread_cond_t not_full;
};
typedef struct fm_spsc_queue fm_spsc_queue_t;

typedef enum {
    FM_SPSC_QUEUE_ERR_OK = 0,
    FM_SPSC_QUEUE_ERR_NOMEM,
    FM_SPSC_QUEUE_ERR_INVALID_ARGS,
    FM_SPSC_QUEUE_ERR_SYSTEM,
    FM_SPSC_QUEUE_ERR_CLOSED, /**< Write closed or read drained. */
    FM_SPSC_QUEUE_ERR_ABORTED,
    FM_SPSC_QUEUE_ERR_BUFFER_TOO_SMALL,
} fm_spsc_queue_error_t;

/**
 * @brief Allocate queue slots and initialize synchronization.
 * @param queue Uninitialized or destroyed queue.
 * @param queue_size Slot count.
 * @param chunk_size_max Maximum elements per block.
 * @param element_size Bytes per element.
 */
fm_spsc_queue_error_t fm_spsc_queue_init(
    fm_spsc_queue_t *queue,
    uint32_t queue_size,
    uint32_t chunk_size_max,
    size_t element_size
);

/**
 * @brief Release queue resources.
 * @param queue Initialized, failed-init, or destroyed queue.
 * @pre All queue users have stopped.
 */
fm_spsc_queue_error_t fm_spsc_queue_destroy(fm_spsc_queue_t *queue);

/**
 * @brief Sample the number of queued blocks.
 * @param queue Initialized queue.
 */
uint32_t fm_spsc_queue_count(fm_spsc_queue_t *queue);

/**
 * @brief Wait for space and copy one block.
 * @param queue Initialized queue.
 * @param samples Nonempty input block, owned by caller.
 */
fm_spsc_queue_error_t fm_spsc_queue_produce(
    fm_spsc_queue_t *queue,
    const fm_samples_chunk_t *samples
);

/**
 * @brief Wait for data and copy one block.
 * @param queue Initialized queue.
 * @param samples Output buffer; size is zero on error.
 * @param capacity Output capacity in elements.
 * @retval FM_SPSC_QUEUE_ERR_BUFFER_TOO_SMALL Block remains queued.
 */
fm_spsc_queue_error_t fm_spsc_queue_consume(
    fm_spsc_queue_t *queue,
    fm_samples_chunk_t *samples,
    size_t capacity
);

/**
 * @brief Close writes and wake waiters, allowing reads to drain.
 * @param queue Initialized queue.
 * @pre Called outside signal handlers.
 */
fm_spsc_queue_error_t fm_spsc_queue_close(fm_spsc_queue_t *queue);

/**
 * @brief Stop reads and writes and wake waiters, overriding close.
 * @param queue Initialized queue.
 * @pre Called outside signal handlers.
 */
fm_spsc_queue_error_t fm_spsc_queue_abort(fm_spsc_queue_t *queue);
