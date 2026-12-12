#pragma once

#include <complex.h>
#include <liquid/liquid.h>
#include <stddef.h>
#include <stdint.h>

#define FM_CHANNEL_RATE 250000

typedef struct {
    uint32_t iq_rate;
    uint32_t audio_rate;
    unsigned deemphasis_us;
} fm_dsp_params_t;

typedef enum {
    FM_DSP_OK = 0,
    FM_DSP_INVALID,
    FM_DSP_NOMEM,
    FM_DSP_PROCESS,
} fm_dsp_error_t;

typedef struct {
    resamp_crcf iq_filter;
    resamp_rrrf audio_filter;
    float complex *channel;
    float *demodulated;
    float *audio;
    size_t capacity;
    float complex previous_iq;
    float previous_audio;
    float deemphasis_a;
    float deemphasis_b;
    float peak;
} fm_dsp_t;

/**
 * @brief Initialize the mono FM decoder.
 * @param dsp Zero-initialized decoder.
 * @param params Sample rates and deemphasis.
 * @param capacity Maximum input block size.
 */
fm_dsp_error_t fm_dsp_init(
    fm_dsp_t *dsp,
    const fm_dsp_params_t *params,
    size_t capacity
);

/**
 * @brief Decode one IQ block to mono PCM16.
 * @param dsp Initialized decoder.
 * @param iq Finite IQ samples with |I|, |Q| <= 2.
 * @param count Input sample count.
 * @param pcm Output buffer.
 * @param capacity Output capacity, at least count.
 * @param written Sample count on success; unchanged on error.
 */
fm_dsp_error_t fm_dsp_process(
    fm_dsp_t *dsp,
    const float complex *iq,
    size_t count,
    int16_t *pcm,
    size_t capacity,
    size_t *written
);

/**
 * @brief Release decoder resources.
 * @param dsp Decoder, including failed initialization.
 */
void fm_dsp_destroy(fm_dsp_t *dsp);
