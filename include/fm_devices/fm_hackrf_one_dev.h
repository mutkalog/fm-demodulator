#pragma once

#include "fm_sdr_dev.h"
#include <SoapySDR/Device.h>
#include <stdbool.h>
#include <stdint.h>

#define FM_HACKRF_READ_SAMPLES 16384

typedef struct {
    int8_t real;
    int8_t imag;
} fm_hackrf_one_sample_t;

typedef struct {
    SoapySDRDevice *dev;
    SoapySDRStream *rx_stream;
    bool active;
    fm_hackrf_one_sample_t samples[FM_HACKRF_READ_SAMPLES];
} fm_hackrf_one_ctx_t;

extern const fm_sdr_rcvr_ops_t fm_hackrf_one_ops;
