#include "spsc_q.h"
#include <complex.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

static bool is_power_of_two(uint32_t num) {
    return num > 0 && (num & (num - 1)) == 0;
}

spsc_queue_error_t spsc_queue_init(
    spsc_queue_t* queue,
    uint32_t queue_size,
    uint32_t chunk_size_max
) {
    if(!queue || !queue_size || !is_power_of_two(queue_size)
       || !is_power_of_two(chunk_size_max)) {
        return SPSC_QUEUE_ERR_INVALID_ARGS;
    }

    printf("queue size %lu, scs %lu\n", sizeof(typeof(*queue->queue)), sizeof(samples_chunk_t));
    queue->queue = calloc(queue_size, sizeof(samples_chunk_t));
    if(!queue->queue) {
        return SPSC_QUEUE_ERR_NOMEM;
    }

    queue->queue_size = queue_size;
    queue->chunk_size_max = chunk_size_max;
    queue->tail = 0;
    queue->head = 0;

    for(uint32_t i = 0; i != queue_size; ++i) {
        queue->queue[i].samples = calloc(chunk_size_max, sizeof(complex float));
        queue->queue[i].size = 0;
    }

    return SPSC_QUEUE_ERR_OK;
}

spsc_queue_error_t spsc_queue_destroy(spsc_queue_t* queue) {
    if(!queue) {
        return SPSC_QUEUE_ERR_INVALID_ARGS;
    }

    for(uint32_t i = 0; i != queue->queue_size; ++i) {
        free(queue->queue[i].samples);
    }
    free(queue->queue);

    return SPSC_QUEUE_ERR_OK;
};

spsc_queue_error_t spsc_queue_produce(
    spsc_queue_t* queue,
    const samples_chunk_t* samples
) {
    if(!queue || !samples || !samples->samples
       || samples->size > queue->chunk_size_max) {
        return SPSC_QUEUE_ERR_INVALID_ARGS;
    }

    uint32_t tail = atomic_load_explicit(&queue->tail, memory_order_relaxed);
    uint32_t head = atomic_load_explicit(&queue->head, memory_order_acquire);

    if(tail - head >= queue->queue_size) {
        return SPSC_QUEUE_ERR_NO_PLACE;
    }

    uint32_t idx = tail & (queue->queue_size - 1);
    printf("idx %u, qs %u \n", idx, queue->queue_size);
    queue->queue[idx].size = samples->size;
    memcpy(queue->queue[idx].samples, samples->samples, samples->size);
    printf("ok\n");
    atomic_store_explicit(&queue->tail, tail + 1, memory_order_release);

    return SPSC_QUEUE_ERR_OK;
}

spsc_queue_error_t spsc_queue_consume(
    spsc_queue_t* queue,
    samples_chunk_t* samples
) {
    if(!queue || !samples || !samples->samples) {
        return SPSC_QUEUE_ERR_INVALID_ARGS;
    }

    uint32_t head = atomic_load_explicit(&queue->head, memory_order_relaxed);
    uint32_t tail = atomic_load_explicit(&queue->tail, memory_order_acquire);

    if(head == tail) {
        samples->size = 0;
        return SPSC_QUEUE_ERR_NO_PLACE;
    }

    uint32_t idx = head & (queue->queue_size - 1);
    memcpy(samples->samples, queue->queue[idx].samples, queue->queue[idx].size);
    samples->size = queue->queue[idx].size;
    atomic_store_explicit(&queue->head, head + 1, memory_order_release);

    return SPSC_QUEUE_ERR_OK;
}
