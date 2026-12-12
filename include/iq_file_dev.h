#pragma once

#include "sdr_dev.h"
#include <stdio.h>

typedef struct {
    FILE *file;
    sdr_rcvr_err_t pending_error;
} iq_file_ctx_t;

extern const sdr_rcvr_ops_t iq_file_ops;
