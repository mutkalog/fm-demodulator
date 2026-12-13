#include "fm_alsa_sink.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(expr)                                                    \
    do {                                                               \
        if(!(expr)) {                                                  \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); \
            abort();                                                   \
        }                                                              \
    } while(0)

static snd_pcm_sframes_t write_result;
static int wait_result;
static int prepare_result;
static int resume_result;
static int drain_result;
static unsigned prepares;
static unsigned resumes;
static unsigned waits;

snd_pcm_sframes_t __wrap_snd_pcm_writei(
    snd_pcm_t *pcm,
    const void *buffer,
    snd_pcm_uframes_t size
) {
    CHECK(pcm && buffer && size == 4);
    return write_result;
}

int __wrap_snd_pcm_wait(snd_pcm_t *pcm, int timeout) {
    CHECK(pcm && timeout == 50);
    ++waits;
    return wait_result;
}

int __wrap_snd_pcm_prepare(snd_pcm_t *pcm) {
    CHECK(pcm);
    ++prepares;
    return prepare_result;
}

int __wrap_snd_pcm_resume(snd_pcm_t *pcm) {
    CHECK(pcm);
    ++resumes;
    return resume_result;
}

int __wrap_snd_pcm_drain(snd_pcm_t *pcm) {
    CHECK(pcm);
    return drain_result;
}

int main(void) {
    fm_alsa_sink_ctx_t ctx = {0};
    fm_pcm_sink_open_params_t params = {.target = "null", .sample_rate = 48000};
    CHECK(fm_alsa_sink_ops.open(&ctx, &params) == FM_PCM_SINK_ERR_OK);
    int16_t samples[4] = {1, -2, 3, -4};

    write_result = 2;
    CHECK(fm_alsa_sink_ops.write(&ctx, samples, 4) == 2);
    write_result = -EAGAIN;
    CHECK(fm_alsa_sink_ops.write(&ctx, samples, 4) == -FM_PCM_SINK_ERR_TIMEOUT);
    CHECK(waits == 1);
    write_result = 0;
    CHECK(fm_alsa_sink_ops.write(&ctx, samples, 4) == -FM_PCM_SINK_ERR_TIMEOUT);
    CHECK(waits == 2);

    write_result = -EPIPE;
    CHECK(fm_alsa_sink_ops.write(&ctx, samples, 4) == -FM_PCM_SINK_ERR_TIMEOUT);
    CHECK(prepares == 1 && ctx.underruns == 1);
    prepare_result = -EIO;
    CHECK(fm_alsa_sink_ops.write(&ctx, samples, 4) == -FM_PCM_SINK_ERR_IO);
    CHECK(ctx.last_alsa_error == -EIO);
    prepare_result = 0;

    write_result = -ESTRPIPE;
    resume_result = -EAGAIN;
    CHECK(fm_alsa_sink_ops.write(&ctx, samples, 4) == -FM_PCM_SINK_ERR_TIMEOUT);
    CHECK(resumes == 1 && prepares == 2);
    resume_result = 0;
    CHECK(fm_alsa_sink_ops.write(&ctx, samples, 4) == -FM_PCM_SINK_ERR_TIMEOUT);
    CHECK(resumes == 2 && prepares == 2);
    resume_result = -ENOSYS;
    CHECK(fm_alsa_sink_ops.write(&ctx, samples, 4) == -FM_PCM_SINK_ERR_TIMEOUT);
    CHECK(prepares == 3);

    write_result = -EINTR;
    CHECK(fm_alsa_sink_ops.write(&ctx, samples, 4) == -FM_PCM_SINK_ERR_TIMEOUT);
    write_result = -EAGAIN;
    wait_result = -EPIPE;
    CHECK(fm_alsa_sink_ops.write(&ctx, samples, 4) == -FM_PCM_SINK_ERR_TIMEOUT);
    CHECK(prepares == 4 && ctx.underruns == 3);
    write_result = -ENODEV;
    CHECK(fm_alsa_sink_ops.write(&ctx, samples, 4) == -FM_PCM_SINK_ERR_IO);
    CHECK(ctx.last_alsa_error == -ENODEV);

    drain_result = -EAGAIN;
    CHECK(fm_alsa_sink_ops.drain(&ctx) == FM_PCM_SINK_ERR_TIMEOUT);
    drain_result = -EINTR;
    CHECK(fm_alsa_sink_ops.drain(&ctx) == FM_PCM_SINK_ERR_TIMEOUT);
    drain_result = -EIO;
    CHECK(fm_alsa_sink_ops.drain(&ctx) == FM_PCM_SINK_ERR_IO);
    drain_result = 0;
    CHECK(fm_alsa_sink_ops.drain(&ctx) == FM_PCM_SINK_ERR_OK);
    CHECK(fm_alsa_sink_ops.close(&ctx) == FM_PCM_SINK_ERR_OK);
    CHECK(!ctx.pcm);
    CHECK(fm_alsa_sink_ops.close(&ctx) == FM_PCM_SINK_ERR_OK);
    puts("ALSA recovery tests passed");
    return 0;
}
