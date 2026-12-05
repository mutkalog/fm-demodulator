#include "hackrf_one_dev.h"
#include <SoapySDR/Errors.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(expr) do { \
    if(!(expr)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); \
        abort(); \
    } \
} while(0)

static int read_result;
static size_t requested;

int SoapySDRDevice_readStream(
    SoapySDRDevice *device,
    SoapySDRStream *stream,
    void *const *buffers,
    size_t count,
    int *flags,
    long long *time_ns,
    long timeout_us
) {
    (void) device;
    (void) stream;
    (void) flags;
    (void) time_ns;
    CHECK(count <= HACKRF_READ_SAMPLES);
    CHECK(timeout_us > 0 && timeout_us <= 100000);
    requested = count;
    hackrf_one_sample_t *samples = buffers[0];
    for(size_t i = 0; i < count; ++i) {
        samples[i] = (hackrf_one_sample_t) {.real = 127, .imag = -127};
    }
    return read_result;
}

int main(void) {
    hackrf_one_ctx_t ctx = {.active = true};
    float complex output[HACKRF_READ_SAMPLES + 1];
    for(size_t i = 0; i < HACKRF_READ_SAMPLES + 1; ++i) {
        output[i] = 42 + 43 * I;
    }
    read_result = 2;
    CHECK(hackrf_one_ops.read(&ctx, output, 4) == 2);
    CHECK(requested == 4);
    CHECK(output[0] == 1 - I && output[1] == 1 - I);
    CHECK(output[2] == 42 + 43 * I && output[3] == 42 + 43 * I);

    CHECK(hackrf_one_ops.read(&ctx, output, HACKRF_READ_SAMPLES + 1) == 2);
    CHECK(requested == HACKRF_READ_SAMPLES);
    CHECK(output[HACKRF_READ_SAMPLES] == 42 + 43 * I);

    read_result = SOAPY_SDR_TIMEOUT;
    CHECK(hackrf_one_ops.read(&ctx, output, 4) == -SDR_RCVR_ERR_TIMEOUT);
    read_result = 0;
    CHECK(hackrf_one_ops.read(&ctx, output, 4) == -SDR_RCVR_ERR_TIMEOUT);
    read_result = SOAPY_SDR_OVERFLOW;
    CHECK(hackrf_one_ops.read(&ctx, output, 4) == -SDR_RCVR_ERR_OVERFLOW);
    read_result = SOAPY_SDR_STREAM_ERROR;
    CHECK(hackrf_one_ops.read(&ctx, output, 4) == -SDR_RCVR_ERR_IO);
    read_result = 5;
    CHECK(hackrf_one_ops.read(&ctx, output, 4) == -SDR_RCVR_ERR_IO);
    ctx.active = false;
    CHECK(hackrf_one_ops.read(&ctx, output, 4) == -SDR_RCVR_ERR_BAD_VAL);
    CHECK(hackrf_one_ops.close(&ctx) == SDR_RCVR_ERR_OK);
    puts("HackRF read tests passed");
    return 0;
}
