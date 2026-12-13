#pragma once

#include "fm_cli.h"
#include "fm_pipeline.h"

/**
 * @brief Initialize the terminal and attach the waterfall callbacks.
 * @param monitor Output monitor for the pipeline.
 * @param options Receiver settings valid until close.
 */
bool fm_tui_open(
    fm_pipeline_monitor_t *monitor,
    const fm_cli_options_t *options
);

/**
 * @brief Restore the terminal after the workers have joined.
 * @param monitor Active terminal monitor.
 */
void fm_tui_close(fm_pipeline_monitor_t *monitor);
