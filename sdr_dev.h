#pragma once
#include <complex.h>
#include <stddef.h>
#include <stdio.h>

enum sdr_rcvr_device {
    SDR_RCVR_TYPE_FILE,
    SDR_RCVR_TYPE_HACKRF,
};
typedef enum sdr_rcvr_device sdr_rcvr_device_t;

struct sdr_rcvr_open_params {
    union {
        struct {
            float sample_rate;
            float center_frequency;
            float bandwidth;
        } hw_open_params;

        struct {
            const char *iq_file;
            size_t sample_size;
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
};
typedef enum sdr_rcvr_err_e sdr_rcvr_err_t;

struct sdr_rcvr_ops {
    sdr_rcvr_err_t (*open)(struct sdr_rcvr_open_params*params);
    ssize_t (*read)(float complex *buf, size_t size);
    sdr_rcvr_err_t (*close)(void);
    sdr_rcvr_err_t (*set_sr)(float sr);
    sdr_rcvr_err_t (*set_bw)(int bw);
    sdr_rcvr_err_t (*set_center_freq)(float center_freq);
    sdr_rcvr_err_t (*set_gain)(sdr_rcvr_gain_t gain_type, int val);
};
typedef struct sdr_rcvr_ops sdr_rcvr_ops_t;
