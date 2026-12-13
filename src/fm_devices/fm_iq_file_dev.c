#include "fm_iq_file_dev.h"
#include <limits.h>
#include <stdint.h>

static fm_sdr_rcvr_err_t iq_file_open(
    void *data,
    const fm_sdr_rcvr_open_params_t *params
) {
    fm_iq_file_ctx_t *ctx = data;
    if(!ctx || !params || ctx->file || !params->file_open_params.iq_file
       || params->file_open_params.sample_size != sizeof(float complex)) {
        return FM_SDR_RCVR_ERR_BAD_VAL;
    }
    ctx->pending_error = FM_SDR_RCVR_ERR_OK;
    ctx->file = fopen(params->file_open_params.iq_file, "rb");
    return ctx->file ? FM_SDR_RCVR_ERR_OK : FM_SDR_RCVR_ERR_IO;
}

static ssize_t iq_file_read(void *data, float complex *buf, size_t size) {
    fm_iq_file_ctx_t *ctx = data;
    if(!ctx || !ctx->file || !buf || !size || size > SIZE_MAX / sizeof(*buf)
       || size > SSIZE_MAX) {
        return -FM_SDR_RCVR_ERR_BAD_VAL;
    }
    if(ctx->pending_error != FM_SDR_RCVR_ERR_OK) {
        return -(ssize_t) ctx->pending_error;
    }

    size_t bytes = fread(buf, 1, size * sizeof(*buf), ctx->file);
    if(ferror(ctx->file) || bytes % sizeof(*buf)) {
        ctx->pending_error = FM_SDR_RCVR_ERR_IO;
    }
    size_t count = bytes / sizeof(*buf);
    if(count) {
        return (ssize_t) count;
    }
    return ctx->pending_error == FM_SDR_RCVR_ERR_OK
               ? 0
               : -(ssize_t) ctx->pending_error;
}

static fm_sdr_rcvr_err_t iq_file_close(void *data) {
    fm_iq_file_ctx_t *ctx = data;
    if(!ctx) {
        return FM_SDR_RCVR_ERR_BAD_VAL;
    }
    int rc = ctx->file ? fclose(ctx->file) : 0;
    ctx->file = NULL;
    ctx->pending_error = FM_SDR_RCVR_ERR_OK;
    return rc ? FM_SDR_RCVR_ERR_IO : FM_SDR_RCVR_ERR_OK;
}

const fm_sdr_rcvr_ops_t fm_iq_file_ops = {
    .open = iq_file_open,
    .read = iq_file_read,
    .close = iq_file_close
};
