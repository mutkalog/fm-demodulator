#pragma once

#include "fm_sdr_dev.h"
#include <stdio.h>

typedef struct {
    FILE *file;
    fm_sdr_rcvr_err_t pending_error;
} fm_iq_file_ctx_t;

extern const fm_sdr_rcvr_ops_t fm_iq_file_ops;
