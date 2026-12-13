#include "fm_dsp.h"
#include <limits.h>
#include <math.h>
#include <stdlib.h>

fm_dsp_error_t fm_dsp_init(
    fm_dsp_t *dsp,
    const fm_dsp_params_t *params,
    size_t capacity
) {
    if(!dsp || !params || dsp->iq_filter || dsp->audio_filter || dsp->channel
       || !capacity || capacity > UINT_MAX
       || capacity > SIZE_MAX / sizeof(float complex)
       || params->iq_rate < FM_CHANNEL_RATE || !params->audio_rate
       || params->audio_rate > FM_CHANNEL_RATE
       || (params->deemphasis_us != 50 && params->deemphasis_us != 75)) {
        return FM_DSP_INVALID;
    }
    dsp->capacity = capacity;
    dsp->previous_iq = 0;
    dsp->previous_audio = 0;
    dsp->peak = 1e-12f;
    dsp->deemphasis_a =
        expf(-1.0f / (FM_CHANNEL_RATE * params->deemphasis_us * 1e-6f));
    dsp->deemphasis_b = 1.0f - dsp->deemphasis_a;
    dsp->channel = calloc(capacity, sizeof(*dsp->channel));
    dsp->demodulated = calloc(capacity, sizeof(*dsp->demodulated));
    dsp->audio = calloc(capacity, sizeof(*dsp->audio));
    if(!dsp->channel || !dsp->demodulated || !dsp->audio) {
        fm_dsp_destroy(dsp);
        return FM_DSP_NOMEM;
    }
    float iq_ratio = (float) FM_CHANNEL_RATE / params->iq_rate;
    float audio_ratio = (float) params->audio_rate / FM_CHANNEL_RATE;
    dsp->iq_filter =
        resamp_crcf_create(iq_ratio, 128, 0.48f * iq_ratio, 80, 32);
    dsp->audio_filter = resamp_rrrf_create(
        audio_ratio,
        128,
        fminf(0.49f, audio_ratio / 2),
        80,
        64
    );
    if(!dsp->iq_filter || !dsp->audio_filter) {
        fm_dsp_destroy(dsp);
        return FM_DSP_NOMEM;
    }
    return FM_DSP_OK;
}

fm_dsp_error_t fm_dsp_process(
    fm_dsp_t *dsp,
    const float complex *iq,
    size_t count,
    int16_t *pcm,
    size_t capacity,
    size_t *written
) {
    if(!dsp || !dsp->iq_filter || !dsp->audio_filter || !written || !iq || !pcm
       || count > dsp->capacity || capacity < count) {
        printf("DEBUG: validation in dsp process\n");
        return FM_DSP_INVALID;
    }
#ifndef NDEBUG
    for(size_t i = 0; i < count; ++i) {
        if(!isfinite(crealf(iq[i])) || !isfinite(cimagf(iq[i]))
           || fabsf(crealf(iq[i])) > 2 || fabsf(cimagf(iq[i])) > 2) {
            return FM_DSP_INVALID;
        }
    }
#endif
    if(!count) {
        *written = 0;
        return FM_DSP_OK;
    }
    unsigned iq_samples_written = 0;

    int rc = resamp_crcf_execute_block(
        dsp->iq_filter,
        (float complex *) iq,
        (unsigned) count,
        dsp->channel,
        &iq_samples_written
    );
    if(rc || iq_samples_written > count) {
        printf("DEBUG: resampled IQ count exceeds capacity\n");
        return FM_DSP_PROCESS;
    }
    for(unsigned i = 0; i < iq_samples_written; ++i) {
        float value = cargf(dsp->previous_iq * conjf(dsp->channel[i]));
        dsp->previous_iq = dsp->channel[i];
        value =
            dsp->deemphasis_a * dsp->previous_audio + dsp->deemphasis_b * value;
        dsp->previous_audio = value;
        dsp->demodulated[i] = value;
    }
    unsigned audio_samples_written = 0;
    rc = resamp_rrrf_execute_block(
        dsp->audio_filter,
        dsp->demodulated,
        iq_samples_written,
        dsp->audio,
        &audio_samples_written
    );
    if(rc || audio_samples_written > capacity) {
        return FM_DSP_PROCESS;
    }
    for(unsigned i = 0; i < audio_samples_written; ++i) {
        float value = dsp->audio[i];
#ifndef NDEBUG
        if(!isfinite(value)) {
            printf("DEBUG: infinite value in translation to pcm\n");
            return FM_DSP_PROCESS;
        }
#endif
        dsp->peak = fmaxf(dsp->peak, fabsf(value));
        value /= dsp->peak;
        pcm[i] = (int16_t) (value * INT16_MAX);
    }
    *written = audio_samples_written;
    return FM_DSP_OK;
}

void fm_dsp_destroy(fm_dsp_t *dsp) {
    if(!dsp) {
        return;
    }
    if(dsp->iq_filter) {
        resamp_crcf_destroy(dsp->iq_filter);
        dsp->iq_filter = NULL;
    }
    if(dsp->audio_filter) {
        resamp_rrrf_destroy(dsp->audio_filter);
        dsp->audio_filter = NULL;
    }
    free(dsp->channel);
    free(dsp->demodulated);
    free(dsp->audio);
    dsp->channel = NULL;
    dsp->demodulated = NULL;
    dsp->audio = NULL;
}
