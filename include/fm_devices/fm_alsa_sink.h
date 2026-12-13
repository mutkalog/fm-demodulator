#pragma once

#include "fm_pcm_sink.h"
#include <alsa/asoundlib.h>

typedef struct {
    snd_pcm_t *pcm;
    unsigned underruns;
    int last_alsa_error; /**< Read after join. */
} fm_alsa_sink_ctx_t;

extern const fm_pcm_sink_ops_t fm_alsa_sink_ops;
