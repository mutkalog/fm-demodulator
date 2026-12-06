#pragma once

#include "pcm_sink.h"
#include <alsa/asoundlib.h>

typedef struct {
    snd_pcm_t *pcm;
    unsigned underruns;
    int last_alsa_error; /**< Read after join. */
} alsa_sink_ctx_t;

extern const pcm_sink_ops_t alsa_sink_ops;
