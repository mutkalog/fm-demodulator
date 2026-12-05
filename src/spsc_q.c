#include "spsc_q.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static void free_slots(spsc_queue_t *queue) {
    if(queue->queue) {
        for(uint32_t i = 0; i < queue->queue_size; ++i) {
            free(queue->queue[i].samples);
        }
        free(queue->queue);
    }
    queue->queue = NULL;
}

spsc_queue_error_t spsc_queue_init(
    spsc_queue_t *queue,
    uint32_t queue_size,
    uint32_t chunk_size_max,
    size_t element_size
) {
    if(!queue) {
        return SPSC_QUEUE_ERR_INVALID_ARGS;
    }
    memset(queue, 0, sizeof(*queue));
    if(!queue_size || !chunk_size_max || !element_size
       || element_size > SIZE_MAX / chunk_size_max) {
        return SPSC_QUEUE_ERR_INVALID_ARGS;
    }
#if SSIZE_MAX < UINT32_MAX
    if(chunk_size_max > SSIZE_MAX) {
        return SPSC_QUEUE_ERR_INVALID_ARGS;
    }
#endif

    queue->queue = calloc(queue_size, sizeof(*queue->queue));
    if(!queue->queue) {
        return SPSC_QUEUE_ERR_NOMEM;
    }
    queue->queue_size = queue_size;
    queue->chunk_size_max = chunk_size_max;
    queue->element_size = element_size;
    queue->state = SPSC_QUEUE_OPEN;

    for(uint32_t i = 0; i < queue_size; ++i) {
        queue->queue[i].samples = calloc(chunk_size_max, element_size);
        if(!queue->queue[i].samples) {
            free_slots(queue);
            return SPSC_QUEUE_ERR_NOMEM;
        }
    }

    if(pthread_mutex_init(&queue->mutex, NULL)) {
        goto fail;
    }
    if(pthread_cond_init(&queue->not_empty, NULL)) {
        pthread_mutex_destroy(&queue->mutex);
        goto fail;
    }
    if(pthread_cond_init(&queue->not_full, NULL)) {
        pthread_cond_destroy(&queue->not_empty);
        pthread_mutex_destroy(&queue->mutex);
        goto fail;
    }
    return SPSC_QUEUE_ERR_OK;

fail:
    free_slots(queue);
    return SPSC_QUEUE_ERR_SYSTEM;
}

spsc_queue_error_t spsc_queue_destroy(spsc_queue_t *queue) {
    if(!queue) {
        return SPSC_QUEUE_ERR_INVALID_ARGS;
    }
    if(queue->queue) {
        pthread_cond_destroy(&queue->not_full);
        pthread_cond_destroy(&queue->not_empty);
        pthread_mutex_destroy(&queue->mutex);
        free_slots(queue);
    }
    return SPSC_QUEUE_ERR_OK;
}

spsc_queue_error_t spsc_queue_produce(
    spsc_queue_t *queue,
    const samples_chunk_t *samples
) {
    if(!queue || !queue->queue || !samples || !samples->samples
       || samples->size <= 0
       || (size_t) samples->size > queue->chunk_size_max) {
        return SPSC_QUEUE_ERR_INVALID_ARGS;
    }
    if(pthread_mutex_lock(&queue->mutex)) {
        return SPSC_QUEUE_ERR_SYSTEM;
    }
    spsc_queue_error_t result = SPSC_QUEUE_ERR_OK;
    while(queue->count == queue->queue_size
          && queue->state == SPSC_QUEUE_OPEN) {
        if(pthread_cond_wait(&queue->not_full, &queue->mutex)) {
            result = SPSC_QUEUE_ERR_SYSTEM;
            goto done;
        }
    }
    if(queue->state != SPSC_QUEUE_OPEN) {
        result = queue->state == SPSC_QUEUE_ABORTED ? SPSC_QUEUE_ERR_ABORTED
                                                    : SPSC_QUEUE_ERR_CLOSED;
        goto done;
    }

    samples_chunk_t *slot = &queue->queue[queue->tail];
    memcpy(
        slot->samples,
        samples->samples,
        (size_t) samples->size * queue->element_size
    );
    slot->size = samples->size;
    queue->tail = (queue->tail + 1) % queue->queue_size;
    ++queue->count;
    pthread_cond_signal(&queue->not_empty);
done:
    pthread_mutex_unlock(&queue->mutex);
    return result;
}

spsc_queue_error_t spsc_queue_consume(
    spsc_queue_t *queue,
    samples_chunk_t *samples,
    size_t capacity
) {
    if(samples) {
        samples->size = 0;
    }
    if(!queue || !queue->queue || !samples || !samples->samples || !capacity) {
        return SPSC_QUEUE_ERR_INVALID_ARGS;
    }
    if(pthread_mutex_lock(&queue->mutex)) {
        return SPSC_QUEUE_ERR_SYSTEM;
    }
    spsc_queue_error_t result = SPSC_QUEUE_ERR_OK;
    while(!queue->count && queue->state == SPSC_QUEUE_OPEN) {
        if(pthread_cond_wait(&queue->not_empty, &queue->mutex)) {
            result = SPSC_QUEUE_ERR_SYSTEM;
            goto done;
        }
    }
    if(queue->state == SPSC_QUEUE_ABORTED) {
        result = SPSC_QUEUE_ERR_ABORTED;
        goto done;
    }
    if(!queue->count) {
        result = SPSC_QUEUE_ERR_CLOSED;
        goto done;
    }

    samples_chunk_t *slot = &queue->queue[queue->head];
    if(capacity < (size_t) slot->size) {
        result = SPSC_QUEUE_ERR_BUFFER_TOO_SMALL;
        goto done;
    }
    memcpy(
        samples->samples,
        slot->samples,
        (size_t) slot->size * queue->element_size
    );
    samples->size = slot->size;
    queue->head = (queue->head + 1) % queue->queue_size;
    --queue->count;
    pthread_cond_signal(&queue->not_full);
done:
    pthread_mutex_unlock(&queue->mutex);
    return result;
}

static spsc_queue_error_t finish_queue(
    spsc_queue_t *queue,
    spsc_queue_state_t state
) {
    if(!queue || !queue->queue) {
        return SPSC_QUEUE_ERR_INVALID_ARGS;
    }
    if(pthread_mutex_lock(&queue->mutex)) {
        return SPSC_QUEUE_ERR_SYSTEM;
    }
    if(queue->state != SPSC_QUEUE_ABORTED) {
        queue->state = state;
    }
    pthread_cond_broadcast(&queue->not_empty);
    pthread_cond_broadcast(&queue->not_full);
    pthread_mutex_unlock(&queue->mutex);
    return SPSC_QUEUE_ERR_OK;
}

spsc_queue_error_t spsc_queue_close(spsc_queue_t *queue) {
    return finish_queue(queue, SPSC_QUEUE_CLOSED);
}

spsc_queue_error_t spsc_queue_abort(spsc_queue_t *queue) {
    return finish_queue(queue, SPSC_QUEUE_ABORTED);
}
