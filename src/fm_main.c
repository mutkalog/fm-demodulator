#include "fm_alsa_sink.h"
#include "fm_cli.h"
#include "fm_pipeline.h"
#include "fm_hackrf_one_dev.h"
#include "fm_iq_file_dev.h"
#include "fm_tui.h"
#include "fm_wav_file_sink.h"
#include <string.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

#define DEFAULT_SAMPLES_CHUNK 8192

static atomic_int stop_signal;

static void request_stop(int signal_number) {
    atomic_store_explicit(&stop_signal, signal_number, memory_order_relaxed);
}

static int run_receiver(const fm_cli_options_t *options) {
    fm_iq_file_ctx_t file_ctx = {0};
    fm_hackrf_one_ctx_t hackrf_ctx = {0};
    fm_rcvr_ctx_t rcvr_ctx = {
        .open_params =
            {.dev_type = FM_SDR_RCVR_TYPE_FILE,
             .file_open_params.iq_file = options->file,
             .file_open_params.sample_size = sizeof(float complex)},
        .ops = &fm_iq_file_ops,
        .dev_ctx = &file_ctx
    };
    if(options->hackrf) {
        rcvr_ctx.open_params = (fm_sdr_rcvr_open_params_t
        ){.dev_type = FM_SDR_RCVR_TYPE_HACKRF,
          .hw_open_params = {
              .sample_rate = options->dsp.iq_rate,
              .center_frequency = options->frequency,
              .bandwidth = options->dsp.iq_rate
          }};
        rcvr_ctx.ops = &fm_hackrf_one_ops;
        rcvr_ctx.dev_ctx = &hackrf_ctx;
    }
    fm_wav_file_sink_ctx_t wav_ctx = {0};
    fm_alsa_sink_ctx_t alsa_ctx = {0};
    fm_sink_ctx_t sink_ctx = {
        .open_params =
            {.target = options->wav ? options->wav : options->audio,
             .sample_rate = options->dsp.audio_rate},
        .ops = options->wav ? &fm_wav_file_sink_ops : &fm_alsa_sink_ops,
        .dev_ctx = options->wav ? (void *) &wav_ctx : (void *) &alsa_ctx
    };
    struct sigaction action = {
        .sa_handler = request_stop,
        .sa_flags = SA_RESTART
    };
    struct sigaction previous_int, previous_term;
    sigemptyset(&action.sa_mask);
    atomic_store(&stop_signal, 0);
    if(sigaction(SIGINT, &action, &previous_int) < 0) {
        perror("sigaction");
        return EXIT_FAILURE;
    }
    if(sigaction(SIGTERM, &action, &previous_term) < 0) {
        perror("sigaction");
        sigaction(SIGINT, &previous_int, NULL);
        return EXIT_FAILURE;
    }
    fm_pipeline_config_t config = {
        .source = &rcvr_ctx,
        .sink = &sink_ctx,
        .dsp = options->dsp,
        .block_size = DEFAULT_SAMPLES_CHUNK,
        .queue_size = 16,
        .stop_requested = &stop_signal
    };
    fm_pipeline_monitor_t monitor;
    if(options->tui) {
        if(!fm_tui_open(&monitor, options)) {
            sigaction(SIGTERM, &previous_term, NULL);
            sigaction(SIGINT, &previous_int, NULL);
            return EXIT_FAILURE;
        }
        config.monitor = &monitor;
    }
    fm_pipeline_result_t result;
    fm_pipeline_error_t status = fm_pipeline_run(&config, &result);
    if(options->tui) {
        fm_tui_close(&monitor);
    }
    sigaction(SIGTERM, &previous_term, NULL);
    sigaction(SIGINT, &previous_int, NULL);
    int signal_number = atomic_load(&stop_signal);
    if(status == FM_PIPELINE_STOPPED) {
        return signal_number ? 128 + signal_number : EXIT_SUCCESS;
    }
    if(status != FM_PIPELINE_OK) {
        fprintf(
            stderr,
            "pipeline=%d source=%d/%d dsp=%d/%d sink=%d/%d\n",
            status,
            result.source,
            rcvr_ctx.last_error,
            result.dsp,
            result.dsp_error,
            result.sink,
            sink_ctx.last_error
        );
        if(result.system_error) {
            fprintf(stderr, "%s\n", strerror(result.system_error));
        }
        if(alsa_ctx.last_alsa_error) {
            fprintf(
                stderr,
                "ALSA: %s\n",
                snd_strerror(alsa_ctx.last_alsa_error)
            );
        }
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

int main(int argc, char *argv[]) {
    fm_cli_options_t options;
    fm_cli_result_t status = fm_cli_parse(argc, argv, &options);
    if(status != FM_CLI_OK) {
        return status == FM_CLI_HELP ? EXIT_SUCCESS : 2;
    }
    int result = run_receiver(&options);
    fm_cli_free(&options);
    return result;
}
