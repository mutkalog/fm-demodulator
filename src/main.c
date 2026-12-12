#include "alsa_sink.h"
#include "fm_pipeline.h"
#include "hackrf_one_dev.h"
#include "iq_file_dev.h"
#include "wav_file_sink.h"
#include <errno.h>
#include <getopt.h>
#include <string.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>

#define DEFAULT_SAMPLES_CHUNK 8192

_Static_assert(ATOMIC_INT_LOCK_FREE == 2, "Signal flag must be lock-free");
static atomic_int stop_signal;

static void request_stop(int signal_number) {
    atomic_store_explicit(&stop_signal, signal_number, memory_order_relaxed);
}

typedef struct {
    const char *file;
    bool hackrf;
    double frequency;
    const char *wav;
    const char *audio;
    fm_dsp_params_t dsp;
} app_options_t;

static void usage(FILE *out, const char *program) {
    fprintf(
        out,
        "Usage: %s (--file IQ | --hackrf --frequency HZ) [options]\n"
        "  --file, -i PATH        Native CF32 IQ file (or positional PATH)\n"
        "  --hackrf, -H           Read HackRF through SoapySDR\n"
        "  --frequency, -f HZ     Station frequency, e.g. 100.5e6\n"
        "  --sample-rate, -r HZ   IQ rate (file: 800000, HackRF: 8000000)\n"
        "  --audio-rate, -a HZ    PCM rate (default: 48000)\n"
        "  --deemphasis, -d US    50 or 75 (default: 75)\n"
        "  --wav, -o PATH         Write PCM16 mono WAV\n"
        "  --audio, -p DEVICE     ALSA device (default: default)\n"
        "  --help, -h             Show this help\n",
        program
    );
}

static bool parse_u32(const char *text, uint32_t *value) {
    char *end;
    errno = 0;
    unsigned long long number = strtoull(text, &end, 10);
    if(errno || end == text || *end || *text == '-' || number > UINT32_MAX) {
        return false;
    }
    *value = (uint32_t) number;
    return true;
}

static bool same_file(const char *input, const char *output) {
    if(!input || !output) {
        return false;
    }
    struct stat a, b;
    return strcmp(input, output) == 0
           || (stat(input, &a) == 0 && stat(output, &b) == 0
               && a.st_dev == b.st_dev && a.st_ino == b.st_ino);
}

static int run_receiver(const app_options_t *options) {
    iq_file_ctx_t file_ctx = {0};
    hackrf_one_ctx_t hackrf_ctx = {0};
    fm_rcvr_ctx_t rcvr_ctx = {
        .open_params =
            {.dev_type = SDR_RCVR_TYPE_FILE,
             .file_open_params.iq_file = options->file,
             .file_open_params.sample_size = sizeof(float complex)},
        .ops = &iq_file_ops,
        .dev_ctx = &file_ctx
    };
    if(options->hackrf) {
        rcvr_ctx.open_params = (sdr_rcvr_open_params_t
        ){.dev_type = SDR_RCVR_TYPE_HACKRF,
          .hw_open_params = {
              .sample_rate = options->dsp.iq_rate,
              .center_frequency = options->frequency,
              .bandwidth = options->dsp.iq_rate
          }};
        rcvr_ctx.ops = &hackrf_one_ops;
        rcvr_ctx.dev_ctx = &hackrf_ctx;
    }
    wav_file_sink_ctx_t wav_ctx = {0};
    alsa_sink_ctx_t alsa_ctx = {0};
    fm_sink_ctx_t sink_ctx = {
        .open_params =
            {.target = options->wav ? options->wav : options->audio,
             .sample_rate = options->dsp.audio_rate},
        .ops = options->wav ? &wav_file_sink_ops : &alsa_sink_ops,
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
    fm_pipeline_result_t result;
    fm_pipeline_error_t status = fm_pipeline_run(&config, &result);
    sigaction(SIGTERM, &previous_term, NULL);
    sigaction(SIGINT, &previous_int, NULL);
    int signal_number = atomic_load(&stop_signal);
    if(status == FM_PIPELINE_STOPPED && signal_number) {
        return 128 + signal_number;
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
    app_options_t options = {
        .audio = "default",
        .dsp = {.audio_rate = 48000, .deemphasis_us = 75}
    };
    static const struct option long_options[] = {
        {"file", required_argument, NULL, 'i'},
        {"hackrf", no_argument, NULL, 'H'},
        {"frequency", required_argument, NULL, 'f'},
        {"sample-rate", required_argument, NULL, 'r'},
        {"audio-rate", required_argument, NULL, 'a'},
        {"deemphasis", required_argument, NULL, 'd'},
        {"wav", required_argument, NULL, 'o'},
        {"audio", required_argument, NULL, 'p'},
        {"help", no_argument, NULL, 'h'},
        {NULL, 0, NULL, 0}
    };
    bool source_selected = false, output_selected = false,
         rate_selected = false;
    int option;
    while((option =
               getopt_long(argc, argv, "i:Hf:r:a:d:o:p:h", long_options, NULL))
          != -1) {
        uint32_t number;
        char *end;
        switch(option) {
            case 'i':
            case 'H':
                if(source_selected) {
                    goto invalid;
                }
                source_selected = true;
                options.hackrf = option == 'H';
                options.file = option == 'i' ? optarg : NULL;
                break;
            case 'f':
                errno = 0;
                options.frequency = strtod(optarg, &end);
                if(errno || end == optarg || *end
                   || !isfinite(options.frequency) || options.frequency <= 0) {
                    goto invalid;
                }
                break;
            case 'r':
            case 'a':
            case 'd':
                if(!parse_u32(optarg, &number)) {
                    goto invalid;
                }
                if(option == 'r') {
                    options.dsp.iq_rate = number;
                    rate_selected = true;
                } else if(option == 'a') {
                    options.dsp.audio_rate = number;
                } else {
                    options.dsp.deemphasis_us = number;
                }
                break;
            case 'o':
            case 'p':
                if(output_selected) {
                    goto invalid;
                }
                output_selected = true;
                if(option == 'o') {
                    options.wav = optarg;
                } else {
                    options.audio = optarg;
                }
                break;
            case 'h':
                usage(stdout, argv[0]);
                return EXIT_SUCCESS;
            default:
                goto invalid;
        }
    }
    if(!source_selected && optind == argc - 1) {
        options.file = argv[optind++];
        source_selected = true;
    }
    if(!rate_selected) {
        options.dsp.iq_rate = options.hackrf ? 8000000 : 800000;
    }
    if(!source_selected || optind != argc
       || (options.hackrf && options.frequency <= 0)
       || (!options.hackrf && options.frequency != 0)
       || options.dsp.iq_rate < FM_CHANNEL_RATE
       || options.dsp.iq_rate > 20000000 || options.dsp.audio_rate < 8000
       || options.dsp.audio_rate > 192000
       || (options.dsp.deemphasis_us != 50 && options.dsp.deemphasis_us != 75
       )) {
        goto invalid;
    }
    if(same_file(options.file, options.wav)) {
        fprintf(stderr, "input and output refer to the same file\n");
        return EXIT_FAILURE;
    }
    return run_receiver(&options);

invalid:
    usage(stderr, argv[0]);
    return 2;
}
