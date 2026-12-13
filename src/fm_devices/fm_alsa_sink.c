#include "fm_alsa_sink.h"
#include <limits.h>
#include <poll.h>

static fm_pcm_sink_err_t alsa_open(
    void *data,
    const fm_pcm_sink_open_params_t *params
) {
    fm_alsa_sink_ctx_t *ctx = data;
    if(!ctx || !params || ctx->pcm || !params->target || !params->sample_rate) {
        return FM_PCM_SINK_ERR_BAD_VAL;
    }
    ctx->underruns = 0;
    int rc = snd_pcm_open(
        &ctx->pcm,
        params->target,
        SND_PCM_STREAM_PLAYBACK,
        SND_PCM_NONBLOCK
    );
    if(rc < 0) {
        ctx->pcm = NULL;
        ctx->last_alsa_error = rc;
        return FM_PCM_SINK_ERR_INIT;
    }
    rc = snd_pcm_set_params(
        ctx->pcm,
        SND_PCM_FORMAT_S16,
        SND_PCM_ACCESS_RW_INTERLEAVED,
        1,
        params->sample_rate,
        1,
        100000
    );
    if(rc < 0) {
        snd_pcm_close(ctx->pcm);
        ctx->pcm = NULL;
        ctx->last_alsa_error = rc;
        return FM_PCM_SINK_ERR_INIT;
    }
    ctx->last_alsa_error = 0;
    return FM_PCM_SINK_ERR_OK;
}

static fm_pcm_sink_err_t recover(fm_alsa_sink_ctx_t *ctx, int error) {
    if(error == -EINTR) {
        return FM_PCM_SINK_ERR_TIMEOUT;
    }
    if(error == -EPIPE) {
        ++ctx->underruns;
        error = snd_pcm_prepare(ctx->pcm);
    } else if(error == -ESTRPIPE) {
        error = snd_pcm_resume(ctx->pcm);
        if(error == -EAGAIN) {
            poll(NULL, 0, 10);
            return FM_PCM_SINK_ERR_TIMEOUT;
        }
        if(error < 0) {
            error = snd_pcm_prepare(ctx->pcm);
        }
    }
    if(error >= 0) {
        return FM_PCM_SINK_ERR_TIMEOUT;
    }
    ctx->last_alsa_error = error;
    return FM_PCM_SINK_ERR_IO;
}

static ssize_t alsa_write(void *data, const int16_t *samples, size_t count) {
    fm_alsa_sink_ctx_t *ctx = data;
    if(!ctx || !ctx->pcm || !samples || !count || count > LONG_MAX) {
        return -FM_PCM_SINK_ERR_BAD_VAL;
    }
    snd_pcm_sframes_t written = snd_pcm_writei(ctx->pcm, samples, count);
    if(written > 0) {
        return written;
    }
    if(written == -EAGAIN || written == 0) {
        int rc = snd_pcm_wait(ctx->pcm, 50);
        if(rc >= 0) {
            return -FM_PCM_SINK_ERR_TIMEOUT;
        }
        return -(ssize_t) recover(ctx, rc);
    }
    return -(ssize_t) recover(ctx, (int) written);
}

static fm_pcm_sink_err_t alsa_drain(void *data) {
    fm_alsa_sink_ctx_t *ctx = data;
    if(!ctx || !ctx->pcm) {
        return FM_PCM_SINK_ERR_BAD_VAL;
    }
    int rc = snd_pcm_drain(ctx->pcm);
    if(rc == -EAGAIN) {
        poll(NULL, 0, 10);
        return FM_PCM_SINK_ERR_TIMEOUT;
    }
    if(rc == -EINTR) {
        return FM_PCM_SINK_ERR_TIMEOUT;
    }
    if(rc < 0) {
        ctx->last_alsa_error = rc;
        return FM_PCM_SINK_ERR_IO;
    }
    return FM_PCM_SINK_ERR_OK;
}

static fm_pcm_sink_err_t alsa_close(void *data) {
    fm_alsa_sink_ctx_t *ctx = data;
    if(!ctx) {
        return FM_PCM_SINK_ERR_BAD_VAL;
    }
    if(!ctx->pcm) {
        return FM_PCM_SINK_ERR_OK;
    }
    int drop = snd_pcm_drop(ctx->pcm);
    int close = snd_pcm_close(ctx->pcm);
    ctx->pcm = NULL;
    int rc = close < 0 ? close : (drop == -EBADFD ? 0 : drop);
    if(rc < 0) {
        ctx->last_alsa_error = rc;
        return FM_PCM_SINK_ERR_IO;
    }
    return FM_PCM_SINK_ERR_OK;
}

const fm_pcm_sink_ops_t fm_alsa_sink_ops = {
    .open = alsa_open,
    .write = alsa_write,
    .drain = alsa_drain,
    .close = alsa_close
};
