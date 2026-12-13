#include "fm_wav_file_sink.h"
#include <string.h>

static void put_u32(uint8_t *out, uint32_t value) {
    for(unsigned i = 0; i < 4; ++i) {
        out[i] = (uint8_t) (value >> (8 * i));
    }
}

static int write_header(fm_wav_file_sink_ctx_t *ctx) {
    uint8_t header[44] = {0};
    memcpy(header, "RIFF", 4);
    put_u32(header + 4, 36 + ctx->data_bytes);
    memcpy(header + 8, "WAVEfmt ", 8);
    put_u32(header + 16, 16);
    header[20] = 1;
    header[22] = 1;
    put_u32(header + 24, ctx->sample_rate);
    put_u32(header + 28, ctx->sample_rate * 2);
    header[32] = 2;
    header[34] = 16;
    memcpy(header + 36, "data", 4);
    put_u32(header + 40, ctx->data_bytes);
    return fwrite(header, 1, sizeof(header), ctx->file) == sizeof(header) ? 0
                                                                          : -1;
}

static fm_pcm_sink_err_t wav_open(
    void *data,
    const fm_pcm_sink_open_params_t *params
) {
    fm_wav_file_sink_ctx_t *ctx = data;
    if(!ctx || !params || ctx->file || !params->target || !params->sample_rate
       || params->sample_rate > UINT32_MAX / 2) {
        return FM_PCM_SINK_ERR_BAD_VAL;
    }
    ctx->file = fopen(params->target, "wb");
    if(!ctx->file) {
        return FM_PCM_SINK_ERR_IO;
    }
    ctx->sample_rate = params->sample_rate;
    ctx->data_bytes = 0;
    if(write_header(ctx) || fflush(ctx->file)
       || fseek(ctx->file, 0, SEEK_CUR)) {
        fclose(ctx->file);
        ctx->file = NULL;
        return FM_PCM_SINK_ERR_IO;
    }
    return FM_PCM_SINK_ERR_OK;
}

static ssize_t wav_write(void *data, const int16_t *samples, size_t count) {
    fm_wav_file_sink_ctx_t *ctx = data;
    if(!ctx || !ctx->file || !samples || !count) {
        return -FM_PCM_SINK_ERR_BAD_VAL;
    }
    if(ferror(ctx->file)) {
        return -FM_PCM_SINK_ERR_IO;
    }
    size_t available = (UINT32_MAX - 36 - ctx->data_bytes) / 2;
    if(!available) {
        return -FM_PCM_SINK_ERR_LIMIT;
    }
    if(count > available) {
        count = available;
    }
    if(count > sizeof(ctx->buffer) / 2) {
        count = sizeof(ctx->buffer) / 2;
    }
    for(size_t i = 0; i < count; ++i) {
        uint16_t value = (uint16_t) samples[i];
        ctx->buffer[2 * i] = (uint8_t) value;
        ctx->buffer[2 * i + 1] = (uint8_t) (value >> 8);
    }
    size_t written = fwrite(ctx->buffer, 1, count * 2, ctx->file);
    ctx->data_bytes += (uint32_t) (written / 2 * 2);
    return written >= 2 ? (ssize_t) (written / 2) : -FM_PCM_SINK_ERR_IO;
}

static fm_pcm_sink_err_t wav_close(void *data) {
    fm_wav_file_sink_ctx_t *ctx = data;
    if(!ctx) {
        return FM_PCM_SINK_ERR_BAD_VAL;
    }
    if(!ctx->file) {
        return FM_PCM_SINK_ERR_OK;
    }
    fm_pcm_sink_err_t rc =
        ferror(ctx->file) ? FM_PCM_SINK_ERR_IO : FM_PCM_SINK_ERR_OK;
    if(fseek(ctx->file, 0, SEEK_SET) || write_header(ctx)) {
        rc = FM_PCM_SINK_ERR_IO;
    }
    if(fclose(ctx->file)) {
        rc = FM_PCM_SINK_ERR_IO;
    }
    ctx->file = NULL;
    return rc;
}

const fm_pcm_sink_ops_t fm_wav_file_sink_ops = {
    .open = wav_open,
    .write = wav_write,
    .close = wav_close
};
