#include "hackrf_one_dev.h"
#include <SoapySDR/Formats.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include <SoapySDR/Device.h>
#include <SoapySDR/Errors.h>
#include "sdr_dev.h"

#define DEBUG 1
#if DEBUG == 1
#define DEBUG_PRINT(...) printf(__VA_ARGS__)
#else
#define DEBUG_PRINT(...)
#endif

typedef struct {
    int8_t real;
    int8_t imag;
} hackrf_one_sample_t;

#define SMPL_BUF_SZ 8192 * 2
static hackrf_one_sample_t smpl_buf[SMPL_BUF_SZ];

static SoapySDRDevice* dev = NULL;
static SoapySDRStream* rx_stream = NULL;
static float lsb = 1 / 127.0f;

static sdr_rcvr_err_t hackrf_one_open(sdr_rcvr_open_params_t* params) {
    size_t length = 0;
    SoapySDRKwargs* devices = SoapySDRDevice_enumerate(NULL, &length);
    if(!length) {
        fprintf(stderr, "Hackrf one dev has not been found\n");
        return SDR_RCVR_ERR_NO_DEV;
    }
    printf("devices: %s\n", SoapySDRKwargs_toString(devices));

    dev = SoapySDRDevice_make(&devices[0]);
    if(!dev) {
        fprintf(stderr, "Failed to make SoapySDR device\n");
        return SDR_RCVR_ERR_INIT;
    }

    if(SoapySDRDevice_setSampleRate(
           dev,
           SOAPY_SDR_RX,
           0,
           params->hw_open_params.sample_rate
       )) {
        fprintf(
            stderr,
            "Failed to set sample rate %f\n",
            params->hw_open_params.sample_rate
        );
        SoapySDRDevice_unmake(dev);
        return SDR_RCVR_ERR_BAD_VAL;
    }

    if(SoapySDRDevice_setFrequency(
           dev,
           SOAPY_SDR_RX,
           0,
           params->hw_open_params.center_frequency,
           NULL
       )) {
        fprintf(
            stderr,
            "Failed to set frequency %f\n",
            params->hw_open_params.center_frequency
        );
        SoapySDRDevice_unmake(dev);
        return SDR_RCVR_ERR_BAD_VAL;
    }

    if(SoapySDRDevice_setBandwidth(
           dev,
           SOAPY_SDR_RX,
           0,
           params->hw_open_params.bandwidth
       )) {
        fprintf(
            stderr,
            "Failed to set bandwidth %f\n",
            params->hw_open_params.center_frequency
        );
        SoapySDRDevice_unmake(dev);
        return SDR_RCVR_ERR_BAD_VAL;
    }

    rx_stream = SoapySDRDevice_setupStream(
        dev,
        SOAPY_SDR_RX,
        SOAPY_SDR_CS8,
        NULL,
        0,
        NULL
    );

    if(!rx_stream) {
        fprintf(stderr, "Failed to setup stream\n");
        SoapySDRDevice_unmake(dev);
        return SDR_RCVR_ERR_INIT;
    }

    if(SoapySDRDevice_activateStream(dev, rx_stream, 0, 0, 0)) {
        fprintf(stderr, "Failed to activate stream\n");
        SoapySDRDevice_closeStream(dev, rx_stream);
        SoapySDRDevice_unmake(dev);
        return SDR_RCVR_ERR_INIT;
    }

    if(SoapySDRDevice_setGainElement(dev, SOAPY_SDR_RX, 0, "LNA", 32)) {  // IF
        fprintf(stderr, "Failed to set gain to LNA\n");
        SoapySDRDevice_deactivateStream(dev, rx_stream, 0, 0);
        SoapySDRDevice_closeStream(dev, rx_stream);
        SoapySDRDevice_unmake(dev);
        return SDR_RCVR_ERR_BAD_VAL;
    }

    if(SoapySDRDevice_setGainElement(dev, SOAPY_SDR_RX, 0, "VGA", 50)) {  // BB
        fprintf(stderr, "Failed to set gain to VGA\n");
        SoapySDRDevice_deactivateStream(dev, rx_stream, 0, 0);
        SoapySDRDevice_closeStream(dev, rx_stream);
        SoapySDRDevice_unmake(dev);
        return SDR_RCVR_ERR_BAD_VAL;
    }

    if(SoapySDRDevice_setGainElement(dev, SOAPY_SDR_RX, 0, "AMP", 0)) {  // RF
        fprintf(stderr, "Failed to set gain to AMP\n");
        SoapySDRDevice_deactivateStream(dev, rx_stream, 0, 0);
        SoapySDRDevice_closeStream(dev, rx_stream);
        SoapySDRDevice_unmake(dev);
        return SDR_RCVR_ERR_BAD_VAL;
    }

    return SDR_RCVR_ERR_OK;
}

static ssize_t hackrf_one_read(float complex* buf, size_t size) {
    void* buffs[] = {(void*) smpl_buf};
    int flags = 0;
    long long time_ns;

    int read = SoapySDRDevice_readStream(
        dev,
        rx_stream,
        buffs,
        size,
        &flags,
        &time_ns,
        1000000000
    );

    if(read < 0) {
        fprintf(
            stderr,
            "Failed read stream: %s (rc=%d)\n flags: %d",
            SoapySDR_errToStr(read),
            read,
            flags
        );
        return 0;
    }

    for(size_t i = 0; i != size; ++i) {
        buf[i] = (((float) smpl_buf[i].real) * lsb)
                 + (((float) smpl_buf[i].imag) * lsb * I);
    }

    return read;
}

static sdr_rcvr_err_t hackrf_one_close(void) {
    if(!dev || !rx_stream) {
        return SDR_RCVR_ERR_INIT;
    }
    SoapySDRDevice_deactivateStream(dev, rx_stream, 0, 0);
    SoapySDRDevice_closeStream(dev, rx_stream);
    SoapySDRDevice_unmake(dev);

    return SDR_RCVR_ERR_OK;
}

sdr_rcvr_err_t hackrf_one_set_sr(float sr) {
    if(!dev) {
        return SDR_RCVR_ERR_INIT;
    }
    // if(SoapySDRDevice_deactivateStream(dev, rx_stream, 0, 0)) {
    //     fprintf(stderr, "Failed to deactivete stream");
    //     return SDR_RCVR_ERR_STOP_STREAM;
    // }

    if(SoapySDRDevice_setSampleRate(dev, SOAPY_SDR_RX, 0, sr)) {
        fprintf(stderr, "Failed to set sample rate %f\n", sr);
        return SDR_RCVR_ERR_BAD_VAL;
    }

    return SDR_RCVR_ERR_OK;
}
sdr_rcvr_err_t hackrf_one_set_bw(float bw) {
    if(SoapySDRDevice_setBandwidth(
           dev,
           SOAPY_SDR_RX,
           0,
           bw
       )) {
        fprintf(
            stderr,
            "Failed to set bandwidth\n"
        );
        return SDR_RCVR_ERR_GENERIC;
    }
    return SDR_RCVR_ERR_OK;
}
sdr_rcvr_err_t hackrf_one_set_center_freq(float center_freq);
sdr_rcvr_err_t hackrf_one_set_gain(sdr_rcvr_gain_t gain_type, int val);

sdr_rcvr_ops_t hackrf_one_ops = {
    .open = hackrf_one_open,
    .read = hackrf_one_read,
    .close = hackrf_one_close
};
