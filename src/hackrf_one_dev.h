#pragma once

#include "sdr_dev.h"
#include <SoapySDR/Device.h>
#include <stdbool.h>
#include <stdint.h>

#define HACKRF_READ_SAMPLES 16384

typedef struct {
    int8_t real;
    int8_t imag;
} hackrf_one_sample_t;

typedef struct {
    SoapySDRDevice *dev;
    SoapySDRStream *rx_stream;
    bool active;
    hackrf_one_sample_t samples[HACKRF_READ_SAMPLES];
} hackrf_one_ctx_t;

extern const sdr_rcvr_ops_t hackrf_one_ops;
