#include "fm_spsc_q.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static void free_slots(fm_spsc_queue_t *queue) {
    if(queue->queue) {
        for(uint32_t i = 0; i < queue->queue_size; ++i) {
            free(queue->queue[i].samples);
        }
        free(queue->queue);
    }
    queue->queue = NULL;
}

fm_spsc_queue_error_t fm_spsc_queue_init(
    fm_spsc_queue_t *queue,
    uint32_t queue_size,
    uint32_t chunk_size_max,
    size_t element_size
) {
    if(!queue) {
        return FM_SPSC_QUEUE_ERR_INVALID_ARGS;
    }
    memset(queue, 0, sizeof(*queue));
    if(!queue_size || !chunk_size_max || !element_size
       || element_size > SIZE_MAX / chunk_size_max) {
        return FM_SPSC_QUEUE_ERR_INVALID_ARGS;
    }
#if SSIZE_MAX < UINT32_MAX
    if(chunk_size_max > SSIZE_MAX) {
        return FM_SPSC_QUEUE_ERR_INVALID_ARGS;
    }
#endif

    queue->queue = calloc(queue_size, sizeof(*queue->queue));
    if(!queue->queue) {
        return FM_SPSC_QUEUE_ERR_NOMEM;
    }
    queue->queue_size = queue_size;
    queue->chunk_size_max = chunk_size_max;
    queue->element_size = element_size;
    queue->state = FM_SPSC_QUEUE_OPEN;

    for(uint32_t i = 0; i < queue_size; ++i) {
        queue->queue[i].samples = calloc(chunk_size_max, element_size);
        if(!queue->queue[i].samples) {
            free_slots(queue);
            return FM_SPSC_QUEUE_ERR_NOMEM;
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
    return FM_SPSC_QUEUE_ERR_OK;

fail:
    free_slots(queue);
    return FM_SPSC_QUEUE_ERR_SYSTEM;
}

fm_spsc_queue_error_t fm_spsc_queue_destroy(fm_spsc_queue_t *queue) {
    if(!queue) {
        return FM_SPSC_QUEUE_ERR_INVALID_ARGS;
    }
    if(queue->queue) {
        pthread_cond_destroy(&queue->not_full);
        pthread_cond_destroy(&queue->not_empty);
        pthread_mutex_destroy(&queue->mutex);
        free_slots(queue);
    }
    return FM_SPSC_QUEUE_ERR_OK;
}

uint32_t fm_spsc_queue_count(fm_spsc_queue_t *queue) {
    pthread_mutex_lock(&queue->mutex);
    uint32_t count = queue->count;
    pthread_mutex_unlock(&queue->mutex);
    return count;
}

fm_spsc_queue_error_t fm_spsc_queue_produce(
    fm_spsc_queue_t *queue,
    const fm_samples_chunk_t *samples
) {
    if(!queue || !queue->queue || !samples || !samples->samples
       || samples->size <= 0
       || (size_t) samples->size > queue->chunk_size_max) {
        return FM_SPSC_QUEUE_ERR_INVALID_ARGS;
    }
    if(pthread_mutex_lock(&queue->mutex)) {
        return FM_SPSC_QUEUE_ERR_SYSTEM;
    }
    fm_spsc_queue_error_t result = FM_SPSC_QUEUE_ERR_OK;
    while(queue->count == queue->queue_size
          && queue->state == FM_SPSC_QUEUE_OPEN) {
        if(pthread_cond_wait(&queue->not_full, &queue->mutex)) {
            result = FM_SPSC_QUEUE_ERR_SYSTEM;
            goto done;
        }
    }
    if(queue->state != FM_SPSC_QUEUE_OPEN) {
        result = queue->state == FM_SPSC_QUEUE_ABORTED
                     ? FM_SPSC_QUEUE_ERR_ABORTED
                     : FM_SPSC_QUEUE_ERR_CLOSED;
        goto done;
    }

    fm_samples_chunk_t *slot = &queue->queue[queue->tail];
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

fm_spsc_queue_error_t fm_spsc_queue_consume(
    fm_spsc_queue_t *queue,
    fm_samples_chunk_t *samples,
    size_t capacity
) {
    if(samples) {
        samples->size = 0;
    }
    if(!queue || !queue->queue || !samples || !samples->samples || !capacity) {
        return FM_SPSC_QUEUE_ERR_INVALID_ARGS;
    }
    if(pthread_mutex_lock(&queue->mutex)) {
        return FM_SPSC_QUEUE_ERR_SYSTEM;
    }
    fm_spsc_queue_error_t result = FM_SPSC_QUEUE_ERR_OK;
    while(!queue->count && queue->state == FM_SPSC_QUEUE_OPEN) {
        if(pthread_cond_wait(&queue->not_empty, &queue->mutex)) {
            result = FM_SPSC_QUEUE_ERR_SYSTEM;
            goto done;
        }
    }
    if(queue->state == FM_SPSC_QUEUE_ABORTED) {
        result = FM_SPSC_QUEUE_ERR_ABORTED;
        goto done;
    }
    if(!queue->count) {
        result = FM_SPSC_QUEUE_ERR_CLOSED;
        goto done;
    }

    fm_samples_chunk_t *slot = &queue->queue[queue->head];
    if(capacity < (size_t) slot->size) {
        result = FM_SPSC_QUEUE_ERR_BUFFER_TOO_SMALL;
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

static fm_spsc_queue_error_t finish_queue(
    fm_spsc_queue_t *queue,
    fm_spsc_queue_state_t state
) {
    if(!queue || !queue->queue) {
        return FM_SPSC_QUEUE_ERR_INVALID_ARGS;
    }
    if(pthread_mutex_lock(&queue->mutex)) {
        return FM_SPSC_QUEUE_ERR_SYSTEM;
    }
    if(queue->state != FM_SPSC_QUEUE_ABORTED) {
        queue->state = state;
    }
    pthread_cond_broadcast(&queue->not_empty);
    pthread_cond_broadcast(&queue->not_full);
    pthread_mutex_unlock(&queue->mutex);
    return FM_SPSC_QUEUE_ERR_OK;
}

fm_spsc_queue_error_t fm_spsc_queue_close(fm_spsc_queue_t *queue) {
    return finish_queue(queue, FM_SPSC_QUEUE_CLOSED);
}

fm_spsc_queue_error_t fm_spsc_queue_abort(fm_spsc_queue_t *queue) {
    return finish_queue(queue, FM_SPSC_QUEUE_ABORTED);
}
