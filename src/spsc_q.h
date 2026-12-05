#pragma once

#include <complex.h>
#include <stdint.h>
#include <stdatomic.h>
#include <sys/types.h>

struct samples_chunk{
    complex float* samples;
    ssize_t size;
};
typedef struct samples_chunk samples_chunk_t;

struct spsc_queue {
    samples_chunk_t* queue;
    uint32_t queue_size;
    uint32_t chunk_size_max;
    _Atomic uint32_t tail;
    _Atomic uint32_t head;
};
typedef struct spsc_queue spsc_queue_t;

enum spsc_queue_error {
    SPSC_QUEUE_ERR_OK = 0,
    SPSC_QUEUE_ERR_NOMEM,
    SPSC_QUEUE_ERR_INVALID_ARGS,
    SPSC_QUEUE_ERR_NOT_EMPTY,
    SPSC_QUEUE_ERR_NO_PLACE,
};
typedef enum spsc_queue_error spsc_queue_error_t;

spsc_queue_error_t spsc_queue_init(
    spsc_queue_t* queue,
    uint32_t queue_size,
    uint32_t chunk_size_max
);
spsc_queue_error_t spsc_queue_destroy(spsc_queue_t* queue);

spsc_queue_error_t spsc_queue_produce(
    spsc_queue_t* queue,
    const samples_chunk_t* samples
);

spsc_queue_error_t spsc_queue_consume(
    spsc_queue_t* queue,
    samples_chunk_t * samples
);
