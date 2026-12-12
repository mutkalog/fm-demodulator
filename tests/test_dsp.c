#include "fm_dsp.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr)                                                    \
    do {                                                               \
        if(!(expr)) {                                                  \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); \
            abort();                                                   \
        }                                                              \
    } while(0)

#define INPUT_COUNT 160003
#define BLOCK_SIZE 8192
#define PI 3.14159265358979323846

static size_t decode(
    const float complex *input,
    int16_t *output,
    bool fragmented
) {
    fm_dsp_t dsp = {0};
    fm_dsp_params_t params = {800000, 48000, 75};
    CHECK(fm_dsp_init(&dsp, &params, BLOCK_SIZE) == FM_DSP_OK);
    size_t total = 0;
    for(size_t pos = 0; pos < INPUT_COUNT;) {
        size_t count = fragmented ? pos % 1021 + 1 : BLOCK_SIZE;
        if(count > INPUT_COUNT - pos) {
            count = INPUT_COUNT - pos;
        }
        size_t written;
        CHECK(
            fm_dsp_process(
                &dsp,
                input + pos,
                count,
                output + total,
                INPUT_COUNT - total,
                &written
            )
            == FM_DSP_OK
        );
        total += written;
        pos += count;
    }
    fm_dsp_destroy(&dsp);
    fm_dsp_destroy(&dsp);
    return total;
}

static void test_tone_and_boundaries(void) {
    float complex *input = calloc(INPUT_COUNT, sizeof(*input));
    int16_t *whole = calloc(INPUT_COUNT, sizeof(*whole));
    int16_t *parts = calloc(INPUT_COUNT, sizeof(*parts));
    CHECK(input && whole && parts);
    double phase = 0;
    for(size_t i = 0; i < INPUT_COUNT; ++i) {
        phase += 2 * PI * 20000 / 800000 * sin(2 * PI * 1000 * i / 800000);
        input[i] = (float) cos(phase) + I * (float) sin(phase);
    }
    size_t count = decode(input, whole, false);
    CHECK(count == decode(input, parts, true));
    CHECK(memcmp(whole, parts, count * sizeof(*whole)) == 0);
    CHECK(fabs((double) count - INPUT_COUNT * 48000.0 / 800000) < 2);

    double real = 0, imag = 0, energy = 0;
    for(size_t i = 2048; i < count; ++i) {
        double angle = 2 * PI * 1000 * i / 48000;
        real += whole[i] * cos(angle);
        imag += whole[i] * sin(angle);
        energy += (double) whole[i] * whole[i];
    }
    CHECK(energy > 0);
    CHECK(2 * (real * real + imag * imag) / ((count - 2048) * energy) > 0.9);
    memset(input, 0, INPUT_COUNT * sizeof(*input));
    count = decode(input, parts, true);
    for(size_t i = 0; i < count; ++i) {
        CHECK(parts[i] == 0);
    }
    free(parts);
    free(whole);
    free(input);
}

static void test_validation(void) {
    fm_dsp_t dsp = {0};
    fm_dsp_params_t params = {800000, 48000, 75};
    CHECK(fm_dsp_init(&dsp, &params, 0) == FM_DSP_INVALID);
    params.iq_rate = 100000;
    CHECK(fm_dsp_init(&dsp, &params, 16) == FM_DSP_INVALID);
    params.iq_rate = 800000;
    params.deemphasis_us = 0;
    CHECK(fm_dsp_init(&dsp, &params, 16) == FM_DSP_INVALID);
    params.deemphasis_us = 50;
    CHECK(fm_dsp_init(&dsp, &params, 16) == FM_DSP_OK);
    float complex input[16] = {0};
    int16_t pcm[16];
    size_t written = 42;
    CHECK(fm_dsp_process(&dsp, input, 16, pcm, 15, &written) == FM_DSP_INVALID);
    CHECK(written == 42);
#ifndef NDEBUG
    input[3] = NAN;
    CHECK(fm_dsp_process(&dsp, input, 16, pcm, 16, &written) == FM_DSP_INVALID);
    CHECK(written == 42);
    input[3] = INFINITY;
    CHECK(fm_dsp_process(&dsp, input, 16, pcm, 16, &written) == FM_DSP_INVALID);
    input[3] = 3;
    CHECK(fm_dsp_process(&dsp, input, 16, pcm, 16, &written) == FM_DSP_INVALID);
    input[3] = 0;
#endif
    CHECK(fm_dsp_process(&dsp, input, 0, pcm, 16, &written) == FM_DSP_OK);
    CHECK(written == 0);
    CHECK(fm_dsp_process(&dsp, input, 16, pcm, 16, &written) == FM_DSP_OK);
    fm_dsp_destroy(&dsp);
}

int main(void) {
    test_tone_and_boundaries();
    test_validation();
    puts("DSP tests passed");
    return 0;
}
