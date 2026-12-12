#pragma once
#include <complex.h>
#include <stddef.h>
#include <sys/types.h>

enum sdr_rcvr_device {
    SDR_RCVR_TYPE_FILE,
    SDR_RCVR_TYPE_HACKRF,
};
typedef enum sdr_rcvr_device sdr_rcvr_device_t;

struct sdr_rcvr_open_params {
    union {
        struct {
            double sample_rate;
            double center_frequency;
            double bandwidth;
        } hw_open_params;

        struct {
            const char *iq_file;
            size_t sample_size; /**< Native complex float only. */
        } file_open_params;
    };
    sdr_rcvr_device_t dev_type;
};
typedef struct sdr_rcvr_open_params sdr_rcvr_open_params_t;

enum sdr_rcvr_gain_e {
    IF = 0,
    BB,
    RF
};
typedef enum sdr_rcvr_gain_e sdr_rcvr_gain_t;

enum sdr_rcvr_err_e {
    SDR_RCVR_ERR_OK = 0,
    SDR_RCVR_ERR_INIT,
    SDR_RCVR_ERR_ALLOC,
    SDR_RCVR_ERR_IO,
    SDR_RCVR_ERR_BAD_VAL,
    SDR_RCVR_ERR_NO_DEV,
    SDR_RCVR_ERR_GENERIC,
    SDR_RCVR_ERR_TIMEOUT,
    SDR_RCVR_ERR_OVERFLOW,
};
typedef enum sdr_rcvr_err_e sdr_rcvr_err_t;

struct sdr_rcvr_ops {
    /**
     * @brief Open a source, releasing partial resources on failure.
     * @param ctx Zero-initialized backend context.
     * @param params Source settings.
     */
    sdr_rcvr_err_t (*open)(void *ctx, const sdr_rcvr_open_params_t *params);
    /**
     * @brief Read IQ samples with bounded waiting.
     * @param ctx Open backend context.
     * @param buf Destination buffer.
     * @param size Capacity in complex samples.
     * @return Sample count, zero for EOF, or a negated SDR_RCVR_ERR code.
     */
    ssize_t (*read)(void *ctx, float complex *buf, size_t size);
    /**
     * @brief Close a source and release its resources.
     * @param ctx Backend context, retained by caller.
     */
    sdr_rcvr_err_t (*close)(void *ctx);
    sdr_rcvr_err_t (*set_sr)(void *ctx, float sr);
    sdr_rcvr_err_t (*set_bw)(void *ctx, int bw);
    sdr_rcvr_err_t (*set_center_freq)(void *ctx, float center_freq);
    sdr_rcvr_err_t (*set_gain)(void *ctx, sdr_rcvr_gain_t gain_type, int val);
};
typedef struct sdr_rcvr_ops sdr_rcvr_ops_t;
