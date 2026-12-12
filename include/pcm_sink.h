#pragma once

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

typedef struct {
    const char *target; /**< WAV path or ALSA device. */
    uint32_t sample_rate;
} pcm_sink_open_params_t;

typedef enum {
    PCM_SINK_ERR_OK = 0,
    PCM_SINK_ERR_BAD_VAL,
    PCM_SINK_ERR_INIT,
    PCM_SINK_ERR_IO,
    PCM_SINK_ERR_TIMEOUT,
    PCM_SINK_ERR_LIMIT,
} pcm_sink_err_t;

typedef struct {
    /**
     * @brief Open a mono S16 sink, releasing partial resources on failure.
     * @param ctx Zero-initialized backend context.
     * @param params Output settings.
     */
    pcm_sink_err_t (*open)(void *ctx, const pcm_sink_open_params_t *params);
    /**
     * @brief Write PCM samples, allowing partial writes.
     * @param ctx Open backend context.
     * @param samples Native int16_t samples.
     * @param count Sample count.
     * @return Positive count or a negated PCM_SINK_ERR code.
     */
    ssize_t (*write)(void *ctx, const int16_t *samples, size_t count);
    /**
     * @brief Drain playback with bounded waiting; optional for files.
     * @param ctx Open backend context.
     * @return OK when drained, TIMEOUT to retry, or an error.
     */
    pcm_sink_err_t (*drain)(void *ctx);
    /**
     * @brief Finalize output without waiting for playback.
     * @param ctx Backend context, retained by caller.
     */
    pcm_sink_err_t (*close)(void *ctx);
} pcm_sink_ops_t;
