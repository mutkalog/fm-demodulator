#pragma once
#include <complex.h>
#include <stddef.h>
#include <sys/types.h>

enum fm_sdr_rcvr_device {
    FM_SDR_RCVR_TYPE_FILE,
    FM_SDR_RCVR_TYPE_HACKRF,
};
typedef enum fm_sdr_rcvr_device fm_sdr_rcvr_device_t;

struct fm_sdr_rcvr_open_params {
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
    fm_sdr_rcvr_device_t dev_type;
};
typedef struct fm_sdr_rcvr_open_params fm_sdr_rcvr_open_params_t;

enum fm_sdr_rcvr_gain_e {
    FM_SDR_RCVR_GAIN_IF = 0,
    FM_SDR_RCVR_GAIN_BB,
    FM_SDR_RCVR_GAIN_RF
};
typedef enum fm_sdr_rcvr_gain_e fm_sdr_rcvr_gain_t;

enum fm_sdr_rcvr_err_e {
    FM_SDR_RCVR_ERR_OK = 0,
    FM_SDR_RCVR_ERR_INIT,
    FM_SDR_RCVR_ERR_ALLOC,
    FM_SDR_RCVR_ERR_IO,
    FM_SDR_RCVR_ERR_BAD_VAL,
    FM_SDR_RCVR_ERR_NO_DEV,
    FM_SDR_RCVR_ERR_GENERIC,
    FM_SDR_RCVR_ERR_TIMEOUT,
    FM_SDR_RCVR_ERR_OVERFLOW,
};
typedef enum fm_sdr_rcvr_err_e fm_sdr_rcvr_err_t;

struct fm_sdr_rcvr_ops {
    /**
     * @brief Open a source, releasing partial resources on failure.
     * @param ctx Zero-initialized backend context.
     * @param params Source settings.
     */
    fm_sdr_rcvr_err_t (*open)(
        void *ctx,
        const fm_sdr_rcvr_open_params_t *params
    );
    /**
     * @brief Read IQ samples with bounded waiting.
     * @param ctx Open backend context.
     * @param buf Destination buffer.
     * @param size Capacity in complex samples.
     * @return Sample count, zero for EOF, or a negated FM_SDR_RCVR_ERR code.
     */
    ssize_t (*read)(void *ctx, float complex *buf, size_t size);
    /**
     * @brief Close a source and release its resources.
     * @param ctx Backend context, retained by caller.
     */
    fm_sdr_rcvr_err_t (*close)(void *ctx);
    fm_sdr_rcvr_err_t (*set_sr)(void *ctx, float sr);
    fm_sdr_rcvr_err_t (*set_bw)(void *ctx, int bw);
    fm_sdr_rcvr_err_t (*set_center_freq)(void *ctx, float center_freq);
    fm_sdr_rcvr_err_t (*set_gain)(
        void *ctx,
        fm_sdr_rcvr_gain_t gain_type,
        int val
    );
};
typedef struct fm_sdr_rcvr_ops fm_sdr_rcvr_ops_t;
