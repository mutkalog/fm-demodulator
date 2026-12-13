#include "fm_cli.h"
#include "fm_cmdline.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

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

void fm_cli_free(fm_cli_options_t *options) {
    free(options->file);
    free(options->wav);
    free(options->audio);
    *options = (fm_cli_options_t){0};
}

fm_cli_result_t fm_cli_parse(int argc, char **argv, fm_cli_options_t *options) {
    struct fm_cmdline_args args = {0};
    *options = (fm_cli_options_t){0};
    if(fm_cmdline_parser(argc, argv, &args) != 0) {
        fm_cmdline_parser_free(&args);
        return FM_CLI_ERROR;
    }
    if(args.help_given) {
        fm_cmdline_parser_print_help();
        fm_cmdline_parser_free(&args);
        return FM_CLI_HELP;
    }

    const char *file = args.file_arg;
    if(args.inputs_num == 1 && !args.file_given && !args.hackrf_given) {
        file = args.inputs[0];
    } else if(args.inputs_num) {
        goto invalid;
    }
    if((file != NULL) + (args.hackrf_given != 0) != 1
       || (args.wav_given && args.audio_given)
       || (args.hackrf_given != 0) != (args.frequency_given != 0)) {
        goto invalid;
    }

    options->hackrf = args.hackrf_flag;
    options->tui = args.tui_flag;
    if(args.frequency_given) {
        char *end;
        errno = 0;
        options->frequency = strtod(args.frequency_arg, &end);
        if(errno || end == args.frequency_arg || *end
           || !isfinite(options->frequency) || options->frequency <= 0) {
            goto invalid;
        }
    }
    options->dsp.iq_rate = options->hackrf ? 8000000 : 800000;
    if((args.sample_rate_given
        && !parse_u32(args.sample_rate_arg, &options->dsp.iq_rate))
       || !parse_u32(args.audio_rate_arg, &options->dsp.audio_rate)
       || !parse_u32(args.deemphasis_arg, &options->dsp.deemphasis_us)
       || options->dsp.iq_rate < FM_CHANNEL_RATE
       || options->dsp.iq_rate > 20000000 || options->dsp.audio_rate < 8000
       || options->dsp.audio_rate > 192000
       || (options->dsp.deemphasis_us != 50 && options->dsp.deemphasis_us != 75
       )) {
        goto invalid;
    }
    if(same_file(file, args.wav_arg)) {
        fprintf(stderr, "input and output refer to the same file\n");
        goto error;
    }

    options->file = file ? strdup(file) : NULL;
    options->wav = args.wav_arg ? strdup(args.wav_arg) : NULL;
    options->audio = strdup(args.audio_arg);
    if((file && !options->file) || (args.wav_arg && !options->wav)
       || !options->audio) {
        perror("strdup");
        goto error;
    }
    fm_cmdline_parser_free(&args);
    return FM_CLI_OK;

invalid:
    fprintf(stderr, "Invalid arguments; use --help for usage.\n");
error:
    fm_cmdline_parser_free(&args);
    fm_cli_free(options);
    return FM_CLI_ERROR;
}
