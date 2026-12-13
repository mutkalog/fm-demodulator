#pragma once

#include "fm_dsp.h"
#include <stdbool.h>

typedef struct {
    char *file;
    bool hackrf;
    bool tui;
    double frequency;
    char *wav;
    char *audio;
    fm_dsp_params_t dsp;
} fm_cli_options_t;

typedef enum {
    FM_CLI_OK,
    FM_CLI_HELP,
    FM_CLI_ERROR
} fm_cli_result_t;

/** @brief Parse and validate arguments into owned options.
 * @param argc Argument count.
 * @param argv Argument vector.
 * @param options Output options, released with fm_cli_free after success.
 */
fm_cli_result_t fm_cli_parse(int argc, char **argv, fm_cli_options_t *options);

/** @brief Release parsed options.
 * @param options Owned options.
 */
void fm_cli_free(fm_cli_options_t *options);
