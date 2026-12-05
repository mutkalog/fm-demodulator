#include "iq_file_dev.h"
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "sdr_dev.h"

#define DEBUG 1
#if DEBUG == 1
#define DEBUG_PRINT(...) printf(__VA_ARGS__)
#else
#define DEBUG_PRINT(...)
#endif

typedef struct {
    uint8_t* file_buf;
    uint32_t size;
    uint32_t cur_pos;
} iq_data_t;

static iq_data_t iq_data;
static size_t sample_size;

static void release_iq_file(void) {
    if(iq_data.file_buf) {
        free(iq_data.file_buf);
    }

    iq_data.file_buf = NULL;
    iq_data.size = 0;
    iq_data.cur_pos = 0;
}

static sdr_rcvr_err_t iq_file_open(struct sdr_rcvr_open_params* params) {
    FILE* iq_file = fopen(params->file_open_params.iq_file, "rb");
    if(!iq_file) {
        perror("cannot open iq file");
        return SDR_RCVR_ERR_IO;
    }

    sample_size = params->file_open_params.sample_size;

    fseek(iq_file, 0, SEEK_END);
    long int size = ftell(iq_file);
    fseek(iq_file, 0, SEEK_SET);
    DEBUG_PRINT("Read file of size %ld\n", size);

    iq_data.file_buf = malloc(size);
    iq_data.size = size;
    iq_data.cur_pos = 0;
    if(!iq_data.file_buf) {
        release_iq_file();
        perror("cannot allocate buffer for iq data");
        return SDR_RCVR_ERR_ALLOC;
    }

    if(fread(iq_data.file_buf, size, 1, iq_file) != 1) {
        fprintf(
            stderr,
            "Failed to read %ld bytes from %s in %s\n",
            size,
            params->file_open_params.iq_file,
            __func__
        );
        release_iq_file();
        return SDR_RCVR_ERR_IO;
    }

    return SDR_RCVR_ERR_OK;
}

static ssize_t iq_file_read(float complex* buf, size_t size) {
    size_t size_bytes = size * sample_size;

    size_t avail = iq_data.size - iq_data.cur_pos;
    if(avail == 0) {
        return 0;
    }

    if(avail < size_bytes) {
        size_bytes = avail;
    }

    memcpy((uint8_t*) buf, iq_data.file_buf + iq_data.cur_pos, size_bytes);
    iq_data.cur_pos += size_bytes;
    DEBUG_PRINT("Read %lu samples\n", size_bytes);
    DEBUG_PRINT("Cur pos %u\n", iq_data.cur_pos);

    return size_bytes / sample_size;
}

static sdr_rcvr_err_t iq_file_close(void) {
    release_iq_file();
    return SDR_RCVR_ERR_OK;
}

sdr_rcvr_ops_t iq_file_ops = {
    .open = iq_file_open,
    .read = iq_file_read,
    .close = iq_file_close
};
