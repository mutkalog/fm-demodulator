#include "fm_hackrf_one_dev.h"
#include <SoapySDR/Errors.h>
#include <SoapySDR/Formats.h>
#include <math.h>

static fm_sdr_rcvr_err_t fm_hackrf_one_close(void *data) {
    fm_hackrf_one_ctx_t *ctx = data;
    if(!ctx) {
        return FM_SDR_RCVR_ERR_BAD_VAL;
    }
    fm_sdr_rcvr_err_t result = FM_SDR_RCVR_ERR_OK;
    if(ctx->active) {
        if(SoapySDRDevice_deactivateStream(ctx->dev, ctx->rx_stream, 0, 0)) {
            result = FM_SDR_RCVR_ERR_IO;
        }
        ctx->active = false;
    }
    if(ctx->rx_stream) {
        if(SoapySDRDevice_closeStream(ctx->dev, ctx->rx_stream)) {
            result = FM_SDR_RCVR_ERR_IO;
        }
        ctx->rx_stream = NULL;
    }
    if(ctx->dev) {
        if(SoapySDRDevice_unmake(ctx->dev)) {
            result = FM_SDR_RCVR_ERR_IO;
        }
        ctx->dev = NULL;
    }
    return result;
}

static fm_sdr_rcvr_err_t fm_hackrf_one_open(
    void *data,
    const fm_sdr_rcvr_open_params_t *params
) {
    fm_hackrf_one_ctx_t *ctx = data;
    if(!ctx || !params || ctx->dev || ctx->rx_stream
       || !isfinite(params->hw_open_params.sample_rate)
       || !isfinite(params->hw_open_params.center_frequency)
       || !isfinite(params->hw_open_params.bandwidth)
       || params->hw_open_params.sample_rate <= 0
       || params->hw_open_params.center_frequency <= 0
       || params->hw_open_params.bandwidth <= 0) {
        return FM_SDR_RCVR_ERR_BAD_VAL;
    }

    size_t length = 0;
    SoapySDRKwargs *devices =
        SoapySDRDevice_enumerateStrArgs("driver=hackrf", &length);
    if(!devices || !length) {
        SoapySDRKwargsList_clear(devices, length);
        return FM_SDR_RCVR_ERR_NO_DEV;
    }
    ctx->dev = SoapySDRDevice_make(&devices[0]);
    SoapySDRKwargsList_clear(devices, length);
    if(!ctx->dev) {
        return FM_SDR_RCVR_ERR_INIT;
    }

    fm_sdr_rcvr_err_t result = FM_SDR_RCVR_ERR_BAD_VAL;
    if(SoapySDRDevice_setSampleRate(
           ctx->dev,
           SOAPY_SDR_RX,
           0,
           params->hw_open_params.sample_rate
       )
       || SoapySDRDevice_setFrequency(
           ctx->dev,
           SOAPY_SDR_RX,
           0,
           params->hw_open_params.center_frequency,
           NULL
       )
       || SoapySDRDevice_setBandwidth(
           ctx->dev,
           SOAPY_SDR_RX,
           0,
           params->hw_open_params.bandwidth
       )
       || SoapySDRDevice_setGainElement(ctx->dev, SOAPY_SDR_RX, 0, "LNA", 32)
       || SoapySDRDevice_setGainElement(ctx->dev, SOAPY_SDR_RX, 0, "VGA", 50)
       || SoapySDRDevice_setGainElement(ctx->dev, SOAPY_SDR_RX, 0, "AMP", 0)) {
        goto fail;
    }

    result = FM_SDR_RCVR_ERR_INIT;
    const size_t channel = 0;
    ctx->rx_stream = SoapySDRDevice_setupStream(
        ctx->dev,
        SOAPY_SDR_RX,
        SOAPY_SDR_CS8,
        &channel,
        1,
        NULL
    );
    if(!ctx->rx_stream) {
        goto fail;
    }
    if(SoapySDRDevice_activateStream(ctx->dev, ctx->rx_stream, 0, 0, 0)) {
        goto fail;
    }
    ctx->active = true;
    return FM_SDR_RCVR_ERR_OK;

fail:
    fm_hackrf_one_close(ctx);
    return result;
}

static ssize_t fm_hackrf_one_read(void *data, float complex *buf, size_t size) {
    fm_hackrf_one_ctx_t *ctx = data;
    if(!ctx || !ctx->active || !buf || !size) {
        return -FM_SDR_RCVR_ERR_BAD_VAL;
    }
    if(size > FM_HACKRF_READ_SAMPLES) {
        size = FM_HACKRF_READ_SAMPLES;
    }
    void *buffers[] = {ctx->samples};
    int flags = 0;
    long long time_ns = 0;
    int count = SoapySDRDevice_readStream(
        ctx->dev,
        ctx->rx_stream,
        buffers,
        size,
        &flags,
        &time_ns,
        100000
    );
    if(count == SOAPY_SDR_TIMEOUT || count == 0) {
        return -FM_SDR_RCVR_ERR_TIMEOUT;
    }
    if(count == SOAPY_SDR_OVERFLOW) {
        return -FM_SDR_RCVR_ERR_OVERFLOW;
    }
    if(count < 0 || (size_t) count > size) {
        return -FM_SDR_RCVR_ERR_IO;
    }
    for(int i = 0; i < count; ++i) {
        buf[i] =
            ctx->samples[i].real / 127.0f + I * (ctx->samples[i].imag / 127.0f);
    }
    return count;
}

const fm_sdr_rcvr_ops_t fm_hackrf_one_ops = {
    .open = fm_hackrf_one_open,
    .read = fm_hackrf_one_read,
    .close = fm_hackrf_one_close
};
